import socket

address = ("127.0.0.1", 49500)

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
    udp.sendto(b"", address)
    udp.sendto(b"ERROR|1|HELLO|1206|Petr|", address)
    udp.sendto(b"ITTOP|1|HELLO|1206", address)

with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp:
    tcp.connect(address)
    tcp.sendall(b"ITTOP|1|MSG|1206|Petr|Hello Ivan!")
    tcp.shutdown(socket.SHUT_WR)

print("Test completed")