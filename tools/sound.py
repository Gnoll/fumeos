#!/usr/bin/env python3
"""Carry the virtual PC's speaker to the browser.
QEMU writes raw 16-bit mono samples into a pipe; this reads it all the time, so QEMU never waits,
and copies what arrives to every listener on a local TCP port. websockify turns that port into
a WebSocket for the screen page (tools/screen.html), which plays it.
usage: sound.py FIFO PORT"""
import os, socket, sys, threading

fifo, port = sys.argv[1], int(sys.argv[2])
listeners, lock = [], threading.Lock()

def accept(srv):
    while True:
        c, _ = srv.accept()
        c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        with lock: listeners.append(c)

srv = socket.create_server(('127.0.0.1', port))
threading.Thread(target=accept, args=(srv,), daemon=True).start()
with open(fifo, 'rb', buffering=0) as f:
    head = f.read(44)                                   # QEMU's WAV header: the page knows the format
    while (b := f.read(4096)):
        with lock:
            for c in listeners[:]:
                try: c.sendall(b)
                except OSError: listeners.remove(c); c.close()
