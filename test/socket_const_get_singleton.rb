# def Socket.const_get is the program's: a literal name reaches it too
require "socket"
def Socket.const_get(n) = "own #{n}"
p Socket.const_get(:AF_INET), Socket.const_get("SOCK_STREAM")
