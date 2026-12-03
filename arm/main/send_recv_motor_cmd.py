# python script to test uart 

import serial # type: ignore
from time import sleep
import struct

COM_Port = 'COM10'  # Change this to your actual COM port
BAUD_Rate = 115200    # Set the baud rate

sleep(2)
# Open the serial port
# Replace 'COM1' with your port name (e.g., '/dev/ttyUSB0' on Linux)

try:
    ser = serial.Serial(COM_Port, baudrate=BAUD_Rate, timeout=1)
    sleep(2.0)
    ser.reset_input_buffer()
    print(f"Opened port: {ser.name}")
        
    motor_data = bytearray([0xff, 0x04, 0x42, 0x31, 0x11])  # Example motor command data
    # first byte: start byte (0xFF)
    # second byte: header byte (just 0x0)
    # the next 6 bytes set neutral speed for all 6 motors and 2 actuators
    # writing and reading serial packets sequentially will cause the motor to stutter, so make sure to do only do one at a time!
    while (True):
        ser.write(motor_data) # Send motor command
        reply = ser.read(5) 

        if len(reply) == 5:
            print(f"Echo received: {list(reply)} | Hex: {reply.hex(' ')}")
            invalid, header, *motors = reply
            if invalid != 0:
                print(f"Invalid reply")
            elif header != motor_data[1]:
                print("unexpected header")
            else:
                print(f"valid reply: {reply.hex(' ')}")
        else:
            print(f"Incomplete/No reply ({len(reply)} bytes): {reply}")
        sleep(0.05)  # 20 Hz loop

except serial.SerialException as e:
    print(f"Error opening or communicating with serial port: {e}")

finally:
    # Close the port if it was opened
    if 'ser' in locals() and ser.is_open:
        ser.close()
        print("Serial port closed.")
