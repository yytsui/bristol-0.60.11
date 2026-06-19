import socket
import time

def send_msg(s, channel, op, ctrl, val):
    val_lsb = val & 0x7F
    val_msb = (val >> 7) & 0x7F
    msg = bytes([
        0xF0,
        83, 76, 97, 98,
        12, 4,
        channel, 0,
        op, ctrl,
        val_lsb, val_msb,
        0xF7
    ])
    s.sendall(msg)

def read_ack(s):
    resp = s.recv(14)
    if len(resp) == 14 and resp[0] == 0xF0 and resp[13] == 0xF7:
        val_lsb = resp[11]
        val_msb = resp[12]
        val = val_lsb | (val_msb << 7)
        return val
    return None

def send_note_on(s, channel, note, velocity):
    msg = bytes([0x90 | channel, note, velocity])
    s.sendall(msg)

def send_note_off(s, channel, note, velocity=0):
    msg = bytes([0x80 | channel, note, velocity])
    s.sendall(msg)

def main():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        s.connect(("127.0.0.1", 5028))
    except ConnectionRefusedError:
        print("Could not connect to Rust synth engine on port 5028. Make sure it is running!")
        return
        
    print("Connected to Rust-Bristol engine!")

    # 1. Send HELLO with 32 voices
    send_msg(s, 0, 127, 0, 0x2000 | 32)
    sid = read_ack(s)
    print(f"Handshake 1 (HELLO) ACK received. Assigned SID: {sid}")
    if sid is None:
        print("Failed to get handshake ACK 1. Exiting.")
        return

    # 2. Send MIDICHANNEL
    send_msg(s, sid, 127, 0, 0x0700 | 0)
    ack2 = read_ack(s)
    print(f"Handshake 2 (MIDICHANNEL) ACK received: {ack2}")

    # 3. Send REQSTART
    send_msg(s, sid, 127, 0, 0x0100)
    ack3 = read_ack(s)
    print(f"Handshake 3 (REQSTART) ACK received: {ack3}")

    # 4. Send INIT_ALGO for BRISTOL_MINI
    send_msg(s, sid, 127, 0, 0x0600 | 0)
    ack4 = read_ack(s)
    print(f"Handshake 4 (INIT_ALGO) ACK received: {ack4}")

    print("Handshake complete! Playing notes and testing parameters...")

    # Let's trigger middle C
    print("Note ON: middle C (60)")
    send_note_on(s, 0, 60, 100)
    time.sleep(0.5)

    # Let's trigger E
    print("Note ON: E (64)")
    send_note_on(s, 0, 64, 100)
    time.sleep(0.5)

    # Let's change filter cutoff (operator 4, controller 0) to a low value
    print("Change filter cutoff to low (1000)")
    send_msg(s, sid, 4, 0, 1000)
    time.sleep(0.5)

    # Change filter cutoff back to high (15000)
    print("Change filter cutoff to high (15000)")
    send_msg(s, sid, 4, 0, 15000)
    time.sleep(0.5)

    print("Note OFF: middle C (60)")
    send_note_off(s, 0, 60)
    time.sleep(0.5)

    print("Note OFF: E (64)")
    send_note_off(s, 0, 64)
    time.sleep(1.0)

    print("All notes off. Closing.")
    s.close()

if __name__ == "__main__":
    main()
