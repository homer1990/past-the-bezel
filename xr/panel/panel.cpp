// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "panel.hpp"
#include "vulkan.hpp"
#ifdef XR_USE_PLATFORM_ANDROID
#include "drivers/quest/controls.hpp"
#include "drivers/quest/hands.hpp"
#include "drivers/quest/extensions.hpp"
#ifdef PTB_ROOM
#include "drivers/quest/board.hpp"
#include "drivers/quest/passthrough.hpp"
#ifdef PTB_ORBIT
#include "orbit_renderer.hpp"
#include "workspace/hand_mask.hpp"
#include "card.hpp"
#ifdef PTB_RELAY
#include "android/jpeg.hpp"
#include "relay/presentation.hpp"
#endif
#endif
#endif
#include "hints.hpp"
#include <android/log.h>
#endif

#include <algorithm>
#include <cstring>
#include <optional>
#include <vector>

namespace ptb {
using detail::check;

namespace {
constexpr auto stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr auto opaque = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

template<class T, class Query>
std::vector<T> enumerate(Query query, T init, const char* operation) {
    std::uint32_t count = 0;
    check(query(0, &count, nullptr), operation);
    if (!count) throw std::runtime_error(std::string("Empty result for ") + operation);
    std::vector<T> values(count, init);
    check(query(count, &count, values.data()), operation);
    values.resize(count);
    return values;
}

} // namespace

struct Panel::Impl {
    XrInstance instance{};
    detail::Vulkan graphics;
    XrSession session{};
    XrSpace local{};
    XrSwapchain swapchain{};
    VkFormat format{};
    std::vector<XrSwapchainImageVulkan2KHR> images;
    State state = State::waiting;
    bool hasImage = false;
    bool ready = false;
    bool stopping = false;
#ifdef XR_USE_PLATFORM_ANDROID
    std::optional<detail::Controls> controls;
    std::optional<detail::Hands> hands;
    detail::Extensions extensions;
    XrSpace view{};
#ifdef PTB_ROOM
#ifdef PTB_ORBIT
    OrbitScene scene;
    // Aggregate counters help distinguish skipped display intervals from
    // loss of tracking. No hand coordinates or application names are logged.
    struct InputStats {
        XrTime first{}, last{};
        unsigned frames{}, skipped{}, point{}, hover{}, hold{}, gaps{};
        unsigned pair{}, swipe{}, curl{}, taps{};
        unsigned spread{}, ready{}, closed{};
        bool flashed{};
    } stats;
    std::vector<OrbitVertex> handMask;
    bool needHints = true, singleHandHints = false;
    detail::EnvironmentDepth depth;
    XrSystemId roomSystem{};
    XrTime nextPermissionCheck{};
    bool depthAllowed = false, triedDepth = false;
    std::optional<detail::OrbitRenderer> orbit;
    void stopDepth() {
        depth.setRunning(false);
        nextPermissionCheck = 0;
        depthAllowed = false;
    }
    void updateDepth(XrTime time) {
        if (!orbit || !extensions.depth || !resumed || !focused || !room.layer() ||
            !workspace.passthrough()) {
            stopDepth();
            return;
        }
        if (time >= nextPermissionCheck) {
            nextPermissionCheck = time + 500'000'000;
            depthAllowed = board.spatialDataAllowed();
            if (depthAllowed && !triedDepth) {
                triedDepth = true;
                depth.open(instance,roomSystem,session,hands.has_value());
            }
        }
        depth.setRunning(depthAllowed && depth.available());
    }
    void flatLauncher(const std::exception& error) {
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Orbit unavailable, using Room: %s", error.what());
        graphics.drain();
        workspace.setOrbit(nullptr);
        orbit.reset();
        depth.close();
    }
#endif
#ifdef PTB_RELAY
    std::optional<relay::Presentation> relayView;
#endif
    Workspace workspace;
    detail::Board board;
    detail::Passthrough room;
    XrSwapchain launcher{};
    std::vector<XrSwapchainImageVulkan2KHR> boardImages;
#else
    Placement placement;
#endif
    void cancelInput() {
#ifdef PTB_ORBIT
        stats = {};
        stopDepth();
#endif
        if (hands) hands->cancel();
#ifdef PTB_ROOM
        workspace.cancel();
#else
        placement.cancelGrab();
#endif
    }
    bool focused = false;
    bool resumed = true;
    bool visible = false;
    std::uint32_t maxLayers = 0;
    XrSwapchain hints{};
    std::vector<XrSwapchainImageVulkan2KHR> hintImages;
    std::optional<bool> nativeSingleHandHints;
    void readControls(const XrFrameState& frame);
    void openControls(XrSystemId system);
    void dropHints() {
        if (hints) xrDestroySwapchain(hints);
        hints = XR_NULL_HANDLE;
        hintImages.clear();
        nativeSingleHandHints.reset();
    }
    bool surfaceSupported = false;
    XrSwapchain surfaceSwapchain{};
#endif

    void open(XrInstanceCreateInfo& info);
    void createSwapchain(XrSwapchain& chain, std::vector<XrSwapchainImageVulkan2KHR>& buffers);
    void transfer(XrSwapchain chain, const std::vector<XrSwapchainImageVulkan2KHR>& buffers,
                  std::span<const std::uint8_t> rgba);
    bool frame(std::span<const std::uint8_t> rgba, XrSwapchain target);
    ~Impl() {
#ifdef PTB_RELAY
        relayView.reset();
#endif
        graphics.drain();
#ifdef PTB_ROOM
#ifdef PTB_ORBIT
        orbit.reset();
        depth.close();
#endif
        room.close();
        if (launcher) xrDestroySwapchain(launcher);
#endif
        // The owner has stopped the codec by now. xrEndSession must not
        // race a decoder still writing into an Android Surface.
        if (stopping) xrEndSession(session);
#ifdef XR_USE_PLATFORM_ANDROID
        hands.reset();
        controls.reset();
        if (view) xrDestroySpace(view);
        dropHints();
        if (surfaceSwapchain) xrDestroySwapchain(surfaceSwapchain);
#endif
        if (swapchain) xrDestroySwapchain(swapchain);
        if (local) xrDestroySpace(local);
        if (session) xrDestroySession(session);
        if (instance) xrDestroyInstance(instance);
    }
};

#ifdef XR_USE_PLATFORM_ANDROID
namespace {
std::vector<XrExtensionProperties> availableExtensions() {
    std::uint32_t count = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr)) || !count)
        return {};
    std::vector<XrExtensionProperties> extensions(count, XrExtensionProperties{XR_TYPE_EXTENSION_PROPERTIES});
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data())))
        return {};
    extensions.resize(count);
    return extensions;
}
} // namespace

Panel::Panel(void* vm, void* activity) : impl(std::make_unique<Impl>()) {
    // Android loaders need the VM before the first OpenXR instance exists.
    PFN_xrVoidFunction initialize{};
    check(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", &initialize),
          "Resolve Android loader initialization");
    if (!initialize) throw std::runtime_error("Missing Android loader initialization");
    const XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, vm, activity};
    check(reinterpret_cast<PFN_xrInitializeLoaderKHR>(initialize)(
              reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loader)), "Initialize Android loader");
    const XrInstanceCreateInfoAndroidKHR platform{
        XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR, nullptr, vm, activity};
    const auto available = availableExtensions();
    auto supports = [&](const char* name) {
        return std::any_of(available.begin(), available.end(), [&](const auto& extension) {
            return std::strcmp(extension.extensionName, name) == 0;
        });
    };
    std::vector<const char*> extensions{XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME,
                                        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME};
    impl->surfaceSupported = supports(XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME);
    if (impl->surfaceSupported) extensions.push_back(XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME);
    impl->extensions.append(extensions, supports);
#ifdef PTB_ROOM
    impl->board.open(vm, activity);
#endif
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    info.next = &platform;
    info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    info.enabledExtensionNames = extensions.data();
    impl->open(info);
}

#ifdef PTB_RELAY
void Panel::startRelay(const char* filesDir) {
    impl->relayView.emplace(filesDir ? filesDir : "", relay::decodeJpeg);
    impl->workspace.setMediaShown(true);
}
#endif

void Panel::setResumed(bool resumed) {
#ifdef PTB_RELAY
    if (impl->resumed && !resumed && impl->relayView) impl->relayView->stop();
#endif
    impl->resumed = resumed;
    if (!resumed) impl->cancelInput();
}

bool Panel::paused() const {
#ifdef PTB_ROOM
    return impl->workspace.media().paused();
#else
    return impl->placement.paused();
#endif
}

bool Panel::requestedHome() const {
#ifdef PTB_ROOM
    return false; // The Room launcher owns navigation within the immersive session.
#else
    return impl->placement.requestedHome();
#endif
}

void Panel::Impl::openControls(XrSystemId system) {
    // Each input source and the overlay can fail independently of playback.
    XrSystemHandTrackingPropertiesEXT tracking{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
    XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
    if (extensions.hands) props.next = &tracking;
    const bool haveProperties = xrGetSystemProperties(instance, system, &props) == XR_SUCCESS;
    if (extensions.hands && haveProperties && tracking.supportsHandTracking) {
        try {
            hands.emplace().open(instance, session);
        } catch (const std::exception& error) {
            hands.reset();
            __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Hands unavailable: %s", error.what());
        }
    }
    try {
        controls.emplace().open(instance, session);
    } catch (const std::exception& error) {
        controls.reset();
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Controls unavailable: %s", error.what());
    }
    maxLayers = haveProperties ? props.graphicsProperties.maxLayerCount : 1;
#ifdef PTB_ROOM
    if (maxLayers < 4) throw std::runtime_error("Room requires at least four composition layers");
    createSwapchain(launcher, boardImages);
    if (extensions.room) {
        try {
            room.open(instance, system, session);
        } catch (const std::exception& e) {
            __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Passthrough unavailable: %s", e.what());
        }
    }
    if (!controls && !hands) throw std::runtime_error("Room needs controllers or hand tracking");
#else
    if (!controls && !hands) return;
#endif
    XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    space.poseInReferenceSpace.orientation.w = 1;
    if (xrCreateReferenceSpace(session, &space, &view) != XR_SUCCESS) {
        view = XR_NULL_HANDLE;
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Viewer space unavailable");
    }
    if (!haveProperties || props.graphicsProperties.maxLayerCount < 3) return;

    try {
        createSwapchain(hints, hintImages);
    } catch (const std::exception& error) {
        dropHints();
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Hints unavailable: %s", error.what());
    }
}

void Panel::Impl::readControls(const XrFrameState& frame) {
    // A skipped render frame is still a valid input frame while focused.
    if ((controls || hands) && resumed && focused) {
        const auto time = frame.predictedDisplayTime;
        std::optional<Input> input = controls ? controls->read(session, local, time) : Input{};
        if (input) {
            if (view) input->head = detail::locateTracked(view, local, time);
            if (hands) hands->read(*input, local, time);
            input->toolbar = hints && nativeSingleHandHints.has_value();
            auto period = frame.predictedDisplayPeriod;
#ifdef PTB_ORBIT
            if (orbit) {
                if (!stats.first) stats.first = time;
                if (stats.last && time > stats.last) {
                    const auto elapsed = time - stats.last;
                    stats.skipped += elapsed > period + period/2;
                    period = elapsed;
                }
                stats.last = time;
            }
#endif
            const float dt = static_cast<float>(period) * 1e-9f;
#ifdef PTB_ROOM
            // Reserve room image, both windows and one pointer before offering a strip.
            const auto used = 1u + (workspace.mediaShown() ? 1u : 0u) + (room.layer() ? 1u : 0u);
            // Never enable an invisible wrist button, even if a pointer enters on this frame.
            if (!input->toolbar || maxLayers < used + (workspace.mediaShown() ? 3u : 2u)) input->hands[0].wrist.reset();
            input->toolbar = input->toolbar && maxLayers >= (room.layer() ? 5u : 4u);
            workspace.update(*input, dt, board);
#ifdef PTB_ORBIT
            if (orbit) {
                ++stats.frames;
                stats.point += std::any_of(input->hands.begin(), input->hands.end(), [](const Hand& h) {
                    return h.palmSample && h.palmSample->shape == Hand::PalmSample::point;
                });
                stats.hover += workspace.hovered() >= 0;
                stats.spread += std::any_of(input->hands.begin(), input->hands.end(), [](const Hand& h) {
                    return h.palmSample && h.palmSample->shape == Hand::PalmSample::spread;
                });
                stats.ready += workspace.reachReady();
                stats.closed += std::any_of(input->hands.begin(), input->hands.end(), [](const Hand& h) {
                    return h.palmSample && h.palmSample->shape == Hand::PalmSample::fist;
                });
                stats.hold += workspace.palmHolding() && !workspace.swiping();
                stats.pair += std::any_of(input->hands.begin(), input->hands.end(), [](const Hand& h) {
                    return h.palmSample && h.palmSample->shape == Hand::PalmSample::pair;
                });
                stats.swipe += workspace.swiping();
                stats.curl += workspace.preparingTap();
                stats.taps += workspace.poked() && !stats.flashed;
                stats.flashed = workspace.poked();
                stats.gaps += workspace.trackingGap();
                if (time - stats.first >= 5'000'000'000) {
                    __android_log_print(ANDROID_LOG_INFO, "PastTheBezel",
                        "Reach frames=%u longIntervals=%u pointing=%u onModel=%u holding=%u frozen=%u "
                        "pair=%u swipe=%u curl=%u flashes=%u openHand=%u grabReady=%u closed=%u",
                        stats.frames,stats.skipped,stats.point,stats.hover,stats.hold,stats.gaps,
                        stats.pair,stats.swipe,stats.curl,stats.taps,stats.spread,stats.ready,stats.closed);
                    stats = {time,time};
                    stats.flashed = workspace.poked();
                }
            }
#endif
#else
            placement.update(*input, dt);
#endif
            return;
        }
    }
    cancelInput();
}

bool Panel::visible() const {
#ifdef PTB_ROOM
    if (!impl->workspace.mediaShown()) return false;
#endif
    return impl->state == State::running && impl->visible;
}

void* Panel::openSurface() {
    if (!visible() || impl->surfaceSwapchain) throw std::logic_error("Cannot open a video surface now");
    if (!impl->surfaceSupported) throw std::runtime_error("XR_KHR_android_surface_swapchain unavailable");
    PFN_xrVoidFunction function{};
    check(xrGetInstanceProcAddr(impl->instance, "xrCreateSwapchainAndroidSurfaceKHR", &function),
          "Resolve Android Surface swapchain");
    if (!function) throw std::runtime_error("Missing Android Surface swapchain function");

    // The decoder supplies the format and images. Only xrDestroySwapchain
    // may be called on this swapchain. Never acquire its images in Vulkan.
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.width = width;
    info.height = height;
    jobject surface{};
    XrSwapchain swapchain{};
    const auto create = reinterpret_cast<PFN_xrCreateSwapchainAndroidSurfaceKHR>(function);
    check(create(impl->session, &info, &swapchain, &surface), "Create Android Surface swapchain");
    impl->surfaceSwapchain = swapchain;
    if (!surface || !swapchain) throw std::runtime_error("Runtime returned an empty Android Surface");
    return surface;
}

void Panel::closeSurface() noexcept {
    if (impl->surfaceSwapchain) {
        xrDestroySwapchain(impl->surfaceSwapchain);
        impl->surfaceSwapchain = XR_NULL_HANDLE;
    }
}

void Panel::presentSurface() {
    if (!visible() || !impl->surfaceSwapchain) throw std::logic_error("No visible video surface");
    impl->frame({}, impl->surfaceSwapchain);
}
#else
Panel::Panel() : impl(std::make_unique<Impl>()) {
    const char* extensions[] = {XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    info.enabledExtensionCount = 1;
    info.enabledExtensionNames = extensions;
    impl->open(info);
}
#endif

Panel::~Panel() = default;

void Panel::Impl::open(XrInstanceCreateInfo& info) {
    std::strcpy(info.applicationInfo.applicationName, "Past the Bezel");
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    check(xrCreateInstance(&info, &instance),
          "Start OpenXR. Check the active runtime and XR_KHR_vulkan_enable2 support");

    XrSystemGetInfo request{XR_TYPE_SYSTEM_GET_INFO};
    request.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId system{};
    check(xrGetSystem(instance, &request, &system), "Connect a headset to the active OpenXR runtime");
    const auto modes = enumerate([&](auto n, auto* count, XrEnvironmentBlendMode* out) {
        return xrEnumerateEnvironmentBlendModes(instance, system, stereo, n, count, out);
    }, XrEnvironmentBlendMode{}, "stereo blend modes");
    if (std::find(modes.begin(), modes.end(), opaque) == modes.end())
        throw std::runtime_error("This experiment requires opaque stereo VR");

    const auto binding = graphics.open(instance, system);
    XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.systemId = system;
    sessionInfo.next = &binding;
    check(xrCreateSession(instance, &sessionInfo, &session), "Create OpenXR session");
    XrReferenceSpaceCreateInfo spaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation.w = 1;
    check(xrCreateReferenceSpace(session, &spaceInfo, &local), "Create local space");

    const auto formats = enumerate([&](auto n, auto* count, std::int64_t* out) {
        return xrEnumerateSwapchainFormats(session, n, count, out);
    }, std::int64_t{}, "swapchain formats");
    for (auto candidate : {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB}) {
        if (std::find(formats.begin(), formats.end(), candidate) != formats.end()) {
            format = candidate;
            break;
        }
    }
    if (format == VK_FORMAT_UNDEFINED) throw std::runtime_error("No RGBA or BGRA sRGB swapchain");

    createSwapchain(swapchain, images);
#ifdef XR_USE_PLATFORM_ANDROID
    openControls(system);
#ifdef PTB_ORBIT
    try {
        roomSystem = system;
        orbit.emplace().open(binding, instance, system, session, format);
        workspace.setOrbit(&scene);
        workspace.setSensitivity(board.sensitivity());
    } catch (const std::exception& error) {
        flatLauncher(error);
    }
#endif
#endif
}

void Panel::Impl::createSwapchain(XrSwapchain& chain, std::vector<XrSwapchainImageVulkan2KHR>& buffers) {
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = format;
    info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
    info.width = width;
    info.height = height;
    check(xrCreateSwapchain(session, &info, &chain), "Create panel swapchain");
    buffers = enumerate([&](auto n, auto* count, XrSwapchainImageVulkan2KHR* out) {
        return xrEnumerateSwapchainImages(chain, n, count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(out));
    }, XrSwapchainImageVulkan2KHR{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR}, "swapchain images");
}

Panel::State Panel::poll() {
    auto& p = *impl;
#ifdef PTB_ROOM
    if (p.workspace.exiting()) return p.state = State::finished;
#endif
#if defined(PTB_ORBIT) && !defined(PTB_RELAY)
    if (p.stopping) {
        // The owner released the decoder on the previous waiting result.
        // Keep the session, spaces and workspace alive across IDLE.
        p.graphics.drain();
        p.stopping = false;
        check(xrEndSession(p.session), "Suspend headset session");
    }
    // READY can arrive before Android restores the activity and window.
    const bool canBegin = p.resumed;
#else
    constexpr bool canBegin = true;
#endif
    while (p.state != State::finished) {
        if (p.ready && canBegin) {
            XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
            begin.primaryViewConfigurationType = stereo;
            check(xrBeginSession(p.session, &begin), "Begin headset session");
            p.ready = false;
            p.state = State::running;
        }
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        auto result = xrPollEvent(p.instance, &event);
        if (result == XR_EVENT_UNAVAILABLE) break;
        check(result, "Poll OpenXR events");
#ifdef PTB_ROOM
        p.room.event(event);
#endif
        if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) return p.state = State::finished;
        if (event.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
        const auto& change = reinterpret_cast<const XrEventDataSessionStateChanged&>(event);
        if (change.session != p.session) continue;
        p.ready = change.state == XR_SESSION_STATE_READY;
#ifdef XR_USE_PLATFORM_ANDROID
#if defined(PTB_ORBIT) && !defined(PTB_RELAY)
        __android_log_print(ANDROID_LOG_INFO, "PastTheBezel", "Orbit XR state %d, resumed %d",
                            static_cast<int>(change.state), p.resumed);
#endif
#ifdef PTB_RELAY
        if (p.focused && change.state != XR_SESSION_STATE_FOCUSED && p.relayView)
            p.relayView->stop();
#endif
        p.focused = change.state == XR_SESSION_STATE_FOCUSED;
        if (!p.focused) p.cancelInput();
        p.visible = change.state == XR_SESSION_STATE_VISIBLE || change.state == XR_SESSION_STATE_FOCUSED;
#endif
        switch (change.state) {
        case XR_SESSION_STATE_STOPPING:
            p.stopping = true;
#if defined(PTB_ORBIT) && !defined(PTB_RELAY)
            // Headset removal can mean STOPPING -> IDLE -> READY.
            p.room.setRunning(false);
            return p.state = State::waiting;
#else
            // Another sharing session requires fresh consent.
            p.state = State::finished;
            break;
#endif
        case XR_SESSION_STATE_EXITING:
        case XR_SESSION_STATE_LOSS_PENDING:
            p.state = State::finished;
            break;
        default: break;
        }
    }
    return p.state;
}

void Panel::Impl::transfer(XrSwapchain chain, const std::vector<XrSwapchainImageVulkan2KHR>& buffers,
                           std::span<const std::uint8_t> rgba) {
    std::uint32_t index{};
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    check(xrAcquireSwapchainImage(chain, &acquire, &index), "Acquire panel image");
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    check(xrWaitSwapchainImage(chain, &wait), "Wait for panel image");
    graphics.upload(buffers.at(index).image, format, rgba);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    check(xrReleaseSwapchainImage(chain, &release), "Release panel image");
}

bool Panel::present(std::span<const std::uint8_t> rgba) {
    return impl->frame(rgba, impl->swapchain);
}

bool Panel::Impl::frame(std::span<const std::uint8_t> rgba, XrSwapchain target) {
    if (state != State::running) throw std::logic_error("No running headset session");
    if (!rgba.empty() && rgba.size() != bytes) throw std::invalid_argument("Wrong RGBA frame size");
    XrFrameState frame{XR_TYPE_FRAME_STATE};
    XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
    check(xrWaitFrame(session, &wait, &frame), "Wait for display time");
    XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
    check(xrBeginFrame(session, &begin), "Begin frame");

    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad.space = local;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = target;
    quad.subImage.imageRect.extent = {width, height};
#ifdef XR_USE_PLATFORM_ANDROID
#ifdef PTB_ROOM
#ifdef PTB_ORBIT
    room.setRunning(resumed && visible && workspace.passthrough());
#else
    room.setRunning(resumed && visible);
#endif
#endif
    readControls(frame);
#ifdef PTB_RELAY
    // Only sample the receiver after processing Pause, Hide and focus changes.
    // Replace stale pixels before adding any media layer to this frame.
    auto& link = relayView.value();
    const auto status = link.update(workspace.mediaShown(), resumed && focused && !workspace.exiting(),
                                    workspace.media().paused(), relay::Presentation::Clock::now());
    if (status == relay::View::hidden) workspace.setMediaShown(false);
    if (frame.shouldRender && link.changed() && status != relay::View::hidden) {
        if (status == relay::View::live) rgba = link.pixels();
        else rgba = board.relayStatus(static_cast<int>(status));
    }
#endif
#ifdef PTB_ROOM
    const auto& placement = workspace.active();
    XrCompositionLayerQuad menu{}, movie{}, watch{};
#endif
    quad.pose = placement.pose();
    quad.size = {placement.width(), placement.height()};
    XrCompositionLayerQuad strip{}, guide{}, pointer{}, tool{};
#else
    quad.pose.orientation.w = 1;
    quad.pose.position.z = -1.5f;
    quad.size = {1.3f, 1.3f * height / width};
#endif

    bool upload = frame.shouldRender && !rgba.empty();
    if (upload) {
#ifdef PTB_ORBIT
        // Orbit stages the pixels once in its own pass. Flat Room still
        // needs a separate compositor swapchain.
        if (!orbit)
#endif
            transfer(swapchain, images, rgba);
        hasImage = true;
    }
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = frame.predictedDisplayTime;
    end.environmentBlendMode = opaque;
    const XrCompositionLayerBaseHeader* layers[9]{};
    auto add = [&](const XrCompositionLayerQuad& item) {
        layers[end.layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&item);
    };
    if (frame.shouldRender && (target != swapchain || hasImage)) {
        end.layers = layers;
#ifdef PTB_ROOM
        const auto* background = room.layer();
        if (background)
            layers[end.layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(background);
        auto paintFlat = [&] {
            auto pixels = board.changes(background != nullptr, workspace.mediaShown(),
                                        workspace.following(), frame.predictedDisplayTime);
            if (!pixels.empty()) transfer(launcher, boardImages, pixels);
        };
#ifdef PTB_ORBIT
        if (!orbit)
#endif
            paintFlat();

        menu = quad;
        menu.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        menu.subImage.swapchain = launcher;
        menu.pose = workspace.board().pose();
        menu.size = {workspace.board().width(), workspace.board().height()};
        movie = quad;
        movie.pose = workspace.media().pose();
        movie.size = {workspace.media().width(), workspace.media().height()};
        bool showMovie = workspace.mediaShown();
#ifdef PTB_ORBIT
        if (workspace.modal()) showMovie = false;
        const bool mediaFrame = showMovie && workspace.mediaOutline();
        if (mediaFrame) showMovie = false;
        updateDepth(frame.predictedDisplayTime);
#endif
        if (showMovie && !workspace.mediaOnTop()) add(movie);
        add(menu);
        if (showMovie && workspace.mediaOnTop()) add(movie);
#else
        add(quad);
#endif
#ifdef XR_USE_PLATFORM_ANDROID
        // A direct Android Surface uses the native strip. The stereo pass
        // owns a separate atlas, so defer native mode changes until needed.
        bool nativeSingle = false;
#ifdef PTB_ORBIT
        if (orbit) nativeSingle = target != swapchain ? workspace.mode() != GrabMode::pinch
                                                      : nativeSingleHandHints.value_or(false);
#endif
        if (hints && nativeSingleHandHints != nativeSingle) {
            try {
                transfer(hints, hintImages, hintAtlas(nativeSingle));
                nativeSingleHandHints = nativeSingle;
            } catch (const std::exception& error) {
                dropHints();
                __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "Hints unavailable: %s", error.what());
            }
        }
        if (hints && resumed && focused) {
            strip = quad;
            strip.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                               XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
            strip.subImage.swapchain = hints;
            const bool editing = placement.optical() && placement.grabbed();
            const int row = editing ? 448 : (placement.optical() ? 256 : 0) + (placement.paused() ? 96 : 0);
            strip.subImage.imageRect = {{0, row}, {1280, 96}};
            strip.size = {placement.width(), placement.width() * Placement::stripHeight};
            strip.pose = placement.offset(0, placement.stripY(), 0);
            const auto handle = placement.handle();
            auto cursor = placement.cursor();
            bool engaged = placement.grabbed();
            float pointerScale = 0.035f;
#ifdef PTB_ORBIT
            if (const auto palm = workspace.palmPointer()) {
                cursor = palm;
                engaged = workspace.palmHolding() || workspace.poked();
                pointerScale = workspace.palmArmed() ? 0.058f : 0.029f;
            }
#endif
            const std::uint32_t needed = handle || cursor ? 1u : 0u;
#ifdef PTB_ROOM
            const bool showStrip =
#ifdef PTB_ORBIT
                !(&placement == &workspace.media() ? workspace.mediaOutline() : workspace.boardOutline()) &&
#endif
                (editing || (&placement == &workspace.media() &&
                maxLayers >= (background ? 5u : 4u)));
            // Keep the touch target visible only while another layer is available.
            if (const auto wrist = workspace.watch(); wrist && end.layerCount + needed < maxLayers) {
                watch = strip;
                watch.pose = *wrist;
                watch.subImage.imageRect = {{160, 192}, {64, 64}};
                watch.size = {0.067f, 0.067f};
                add(watch);
            }
#else
            const bool showStrip = true;
#endif
            if (showStrip && end.layerCount + needed < maxLayers) add(strip);
            if (editing && end.layerCount + (handle ? 2u : 1u) < maxLayers) {
                guide = strip;
                guide.subImage.imageRect = {{0, 552}, {288, 162}};
                guide.size = quad.size;
                guide.pose = placement.offset(0, 0, 0.001f);
                add(guide);
            }
            // On a three-layer runtime give the moving tool priority over
            // the centre marker. Both cursors use the same static atlas.
            if (cursor && end.layerCount + (handle ? 1u : 0u) < maxLayers) {
                pointer = strip;
                pointer.pose = *cursor;
                pointer.subImage.imageRect = {{engaged ? 64 : 0, 192}, {64, 64}};
                const float size = placement.width() * pointerScale;
                pointer.size = {size, size};
                add(pointer);
            }
            if (handle && end.layerCount < maxLayers) {
                tool = strip;
                const int x = 320 + 240 * static_cast<int>(handle->tool);
                tool.subImage.imageRect = {{x, handle->engaged ? 632 : 552}, {240, 72}};
                const float pixel = placement.width() / 1280;
                tool.size = {240 * pixel, 72 * pixel};
                // The ring is at (36,36), 84 pixels left of the sprite centre.
                tool.pose = placement.offset(handle->u * placement.width() + 84 * pixel,
                                             handle->v * placement.height(), 0.003f);
                add(tool);
            }
        }
#endif
#ifdef PTB_ORBIT
        if (orbit) {
            // Assemble legacy quads first so a failed stereo pass can fall
            // back in this very frame. Only the wrist shortcut and a decoder
            // using a direct Android Surface need separate compositor layers.
            const bool direct = target != swapchain && !mediaFrame;
            try {
                auto pixels = board.changes(background != nullptr, workspace.mediaShown(),
                    workspace.following(), frame.predictedDisplayTime, true, workspace.mode(), workspace.aimDisplay());
                scene.page(board.page());
                handMask.clear();
                if (background && hands && resumed && focused)
                    for (const auto& joints : hands->joints) appendHandMask(handMask, joints);

                std::array<XrCompositionLayerQuad, 4> sprites;
                std::size_t spriteCount = 0;
                bool wristVisible = false;
                for (std::uint32_t i = 0; i < end.layerCount; ++i) {
                    if (layers[i]->type != XR_TYPE_COMPOSITION_LAYER_QUAD) continue;
                    const auto* q = reinterpret_cast<const XrCompositionLayerQuad*>(layers[i]);
                    if (q == &watch) wristVisible = true;
                    else if (!direct && q->subImage.swapchain == hints) sprites.at(spriteCount++) = *q;
                }
                std::vector<std::uint8_t> controlsImage;
                const bool single = workspace.mode() != GrabMode::pinch;
                if (spriteCount && (needHints || single != singleHandHints)) {
                    controlsImage = hintAtlas(single);
                    singleHandHints = single;
                }
                const auto map = depth.acquire(local,frame.predictedDisplayTime);
                const detail::OrbitLayers extra{handMask, showMovie && !direct ? &movie : nullptr,
                    rgba, {sprites.data(), spriteCount}, controlsImage, workspace.mediaOnTop(),
                    map ? &*map : nullptr, workspace.boardOutline(), mediaFrame ? &movie : nullptr};
                const auto* projection = orbit->draw(local, frame.predictedDisplayTime, workspace.board().pose(),
                    workspace.board().width(), scene.changes(workspace.hovered()), pixels, extra);
                // Invalid eye tracking stages pixels but submits no projection.
                // Keep the decoder frame pending and never ACK it to Relay.
                if (!projection) upload = false;
                workspace.observeRoom(depth.running() && projection ? orbit->previousDepth() : nullptr,
                                      float(frame.predictedDisplayPeriod)*1e-9f);
                if (!controlsImage.empty()) needHints = false;
                // Keep the relative order of any native layers still in use.
                std::uint32_t used = 0;
                for (std::uint32_t i = 0; i < end.layerCount; ++i) {
                    if (layers[i] == reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menu)) {
                        if (projection)
                            layers[used++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(projection);
                    } else if (direct || layers[i]->type == XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB ||
                               (wristVisible && layers[i] == reinterpret_cast<const XrCompositionLayerBaseHeader*>(&watch))) {
                        layers[used++] = layers[i];
                    }
                }
                end.layerCount = used;
            } catch (const std::exception& error) {
                flatLauncher(error);
                // Never reuse an earlier desktop when switching renderers.
                if (upload) transfer(swapchain, images, rgba);
                else {
#ifdef PTB_RELAY
                    link.stop();
                    transfer(swapchain, images, board.relayStatus(static_cast<int>(relay::View::waiting)));
#else
                    transfer(swapchain, images, testCard());
#endif
                }
                paintFlat();
            }
        }
#endif
    }
    check(xrEndFrame(session, &end), "Present panel");
#ifdef PTB_RELAY
    if (upload && !workspace.modal()) link.submitted();
#endif
    return upload;
}

} // namespace ptb
