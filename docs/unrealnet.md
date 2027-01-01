# Unrealnet

*A thought experiment about a global network of local spaces.*

Imagine two people repairing a device together, a thousand kilometres apart. You're in a workshop. Your friend is on a train with a headset. You invite them to see a schematic, a meter reading and, for the next minute, a live view of the board. They point to a connector. You see the pointer land on the same connector, even though their schematic is on a virtual wall and yours sits next to the soldering iron.

The train leaves Wi-Fi coverage. The diagram might freeze briefly as the connection changes. Your friend's local view should stay steady. An expired camera grant should stay expired when cellular service takes over.

## What would make that possible?

The useful common reference is often **the object itself**. A pointer on a diagram can travel as a position within the diagram. Each viewer maps that point into a local space. Only people sharing a real bench need to agree on the location of that bench.

Imagine a federation of independently run rooms. A room can offer another room a particular view of an object. The receiver chooses where to put it. The origin decides which actions it will accept. A global directory of private rooms, a universal coordinate system and a single operator would all be optional.

| Across rooms | Kept local by default |
| --- | --- |
| An invitation to a particular surface, with a lifetime | Other running apps and nearby devices |
| Coordinates on a shared diagram and its revision | The room map and the viewer's head movement |
| A selected instrument reading with its age | The underlying device's controls and network address |
| A deliberate, time-limited camera stream | Every other sensor and its history |

Fibre, Wi-Fi and cellular links give us different paths between rooms. They also give us variable delay, outages and reconnects. A viewer needs to distinguish a live value from a stale one. An invitation needs an identity and an expiry independent of the current IP address. A delayed click must never be replayed as a fresh command to a physical device.

## A public square with more than one layer

Imagine standing at a bus stop. The transit authority has placed a live timetable above the sign. A local history group has pinned a photograph of the street in 1920 to the same corner. You can subscribe to either layer, both or neither. A visitor could leave a public annotation on a community layer without changing the timetable.

Who gets to place something in a public space? Nobody needs to own the coordinates. Each publisher can run a layer, and each viewer chooses which publishers to trust. People should be able to inspect the source and age of an object, mute a publisher, report abuse and clear their view immediately. A shared physical location is no proof of authorship.

### Darkplaces

Some spaces may have no human-facing entrance at all. A maintenance service might see a history of sensor readings associated with the bus stop. A human walking past sees nothing, even when their headset knows exactly where they are. Such spaces could serve ordinary automation or be abused. Making them invisible raises questions about oversight, especially when an object can affect the physical world.

Four questions are independent.

- **Discovery.** Does a directory list the space? Can a visitor find it by looking at the sign?
- **Admission.** Can anyone enter, or does the owner require an invitation or a service identity?
- **Presentation.** Does the space offer a visible scene, a machine-readable interface or both?
- **Authority.** Who may read an object, publish one or operate a device? Who can revoke that access?

An unlisted space can still be open to anyone who finds it. A public timetable can offer a machine-readable feed. A restricted service can have a perfectly ordinary graphical interface for its operator. A device owner should be able to inspect and revoke grants even when the service has no visual presence.

## A small way to challenge the idea

Open two clients with unrelated layouts. Pin a drawing to a desk in one and a wall in the other. Put a cursor on the same component in both. Resize one drawing, interrupt the link and revoke the invitation while the other client is offline. Reconnect.

Does the pointer still refer to the correct revision of the drawing? Does the viewer know when data went stale? Can the origin refuse further access without receiving the other room's map? What happens to pixels the viewer already received?

These questions are open. This page describes a direction for future experiments. The local handoff demo runs entirely in one browser tab.
