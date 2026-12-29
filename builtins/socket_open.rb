# TCPSocket.open and the other socket classes' open with a block, and
# Socket.tcp and Socket.unix with one, spliced by the parser for a program
# that calls one. The analysis hands this the call without its block, open's
# own `new` (desugar_socket_open): CRuby yields the socket, closes it when the
# block ends any way, and answers the block's value. A socket the block closed
# already is closed again without an error, as IO#close is. A block argument
# that is nil when the call runs (`TCPSocket.open(h, p, &b)`) leaves the
# blockless form, which answers the socket.
class IO
  def self.__sp_socket_open(sock)
    return sock unless block_given?
    begin
      yield sock
    ensure
      sock.close
    end
  end

  # The same of Addrinfo#connect, #connect_from, #connect_to, #listen and
  # #bind. The call may be another class's: a Socket's own #connect, #listen
  # and #bind answer 0 and take no block.
  def self.__sp_addrinfo_open(sock)
    return sock unless block_given? && sock.is_a?(Socket)
    begin
      yield sock
    ensure
      sock.close
    end
  end
end
