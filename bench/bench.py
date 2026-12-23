#!/usr/bin/env python3
"""Control the bench hooks in superdirt.scd: bench.py record FILE | stop | cpu"""
import os
import socket
import sys


def osc_string(text):
    data = text.encode() + b"\0"
    return data + b"\0" * (-len(data) % 4)


command = sys.argv[1]
message = osc_string(f"/bench/{command}")
if command == "record":
    message += osc_string(",s") + osc_string(os.path.abspath(sys.argv[2]))
else:
    message += osc_string(",")
socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(message, ("127.0.0.1", 57120))
