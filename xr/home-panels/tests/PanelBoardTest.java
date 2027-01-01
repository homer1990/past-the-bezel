// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import static io.github.homer1990.pastthebezel.trio.PanelBoard.Slot.*;

public final class PanelBoardTest {
    private static final class FakePanel implements PanelBoard.Panel {
        private final int task;
        int updates;
        FakePanel(int task) { this.task = task; }
        public int task() { return task; }
        public void refresh() { ++updates; }
    }

    private static void check(boolean value, String test) {
        if (!value) throw new AssertionError(test);
    }

    public static void main(String[] args) {
        PanelBoard board = new PanelBoard();
        FakePanel a = new FakePanel(12), b = new FakePanel(20), c = new FakePanel(33);
        board.started(A, a);
        check(!board.beginLaunch(A, 100), "already visible");
        check(board.beginLaunch(B, 100), "open B");
        check(!board.beginLaunch(B, 101), "double tap");
        check(board.beginLaunch(C, 102), "parallel target");
        board.failed(C);
        check(board.beginLaunch(C, 103), "retry after rejection");
        check(board.beginLaunch(B, 2600), "retry missing launch");
        board.started(B, b);
        board.started(C, c);
        check(!board.sharesTask(A) && !board.sharesTask(B) && !board.sharesTask(C), "separate tasks");
        check(a.updates == 3 && b.updates == 2 && c.updates == 1, "all cards updated");
        board.stopped(A, a);
        check(board.task(A) == -1 && board.task(B) == 20 && board.task(C) == 33, "close A only");
        check(board.beginLaunch(A, 2700), "reopen A from B or C");
        FakePanel replacement = new FakePanel(20);
        board.started(A, replacement);
        board.stopped(A, a);
        check(board.task(A) == 20 && board.sharesTask(A) && board.sharesTask(B), "shared task flagged");
        check(!board.sharesTask(C), "unrelated task");
        board.stopped(A, replacement);
        check(!board.sharesTask(B), "recovery");
        board.stopped(B, b);
        board.stopped(C, c);
        check(board.beginLaunch(B, 2701), "onStart cleared pending");
        System.out.println("PASS Trio task state, opening, closing, retries and reuse");
    }
}
