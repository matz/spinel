# Socket's server methods, spliced by the parser for a program that calls one:
# the loops (Socket.accept_loop, .tcp_server_loop, .udp_server_loop,
# .udp_server_loop_on, .unix_server_loop), what they are made of
# (.udp_server_sockets, .udp_server_recv, .unix_server_socket) and
# Socket::UDPSource, the sender a UDP loop's block replies to. A loop runs
# until its block leaves it, and closes the sockets it opened then.
class Socket
  # Each connection to any of the listening sockets, with its Addrinfo where
  # the listener is a Socket (a TCPServer and a UNIXServer give none)
  def self.accept_loop(*sockets)
    sockets.flatten!(1)
    raise ArgumentError, "no sockets" if sockets.empty?
    loop do
      readable, = IO.select(sockets)
      readable.each do |server|
        sock, addr = server.accept_nonblock(exception: false)
        next if sock == :wait_readable   # (another process took it)
        yield sock, addr
      end
    end
  end

  def self.tcp_server_loop(host = nil, port, &block)
    sockets = Socket.tcp_server_sockets(host, port)
    begin
      accept_loop(sockets, &block)
    ensure
      sockets.each { |s| s.close }
    end
  end

  # A path left by a server of this user's is taken over; with a block, the
  # path is removed after it. A name in Linux's abstract namespace, which an
  # empty path asks the system to pick, has no file.
  def self.unix_server_socket(path)
    file = !RUBY_PLATFORM.include?("linux") || !(path.empty? || path.start_with?("\0"))
    if file
      begin
        stat = File.lstat(path)
        File.unlink(path) if stat.socket? && stat.owned?
      rescue Errno::ENOENT
      end
    end
    server = Addrinfo.unix(path).listen
    return server unless block_given?
    begin
      yield server
    ensure
      server.close
      File.unlink(path) if file
    end
  end

  def self.unix_server_loop(path, &block)
    unix_server_socket(path) { |server| accept_loop(server, &block) }
  end

  # A socket for each address of the host. The IPv4 wildcard is one for each
  # address of this machine, so that a reply comes from the address its
  # datagram was sent to; the IPv6 one asks for that address with each.
  def self.udp_server_sockets(host = nil, port)
    addresses = []
    Addrinfo.getaddrinfo(host, port, nil, :DGRAM, nil, Socket::AI_PASSIVE).each do |ai|
      if ai.ipv4? && ai.ip_address == "0.0.0.0"
        Socket.ip_address_list.each { |a| addresses << Addrinfo.udp(a.ip_address, ai.ip_port) if a.ipv4? }
      else
        addresses << ai
      end
    end
    addresses.uniq! { |a| a.to_sockaddr }
    sockets = addresses[0].ip_port == 0 ? __sp_udp_any_port(addresses) : __sp_udp_port(addresses)
    sockets.each do |s|
      at = s.local_address
      s.setsockopt(:IPV6, :RECVPKTINFO, 1) if at.ipv6? && at.ip_address == "::"
    end
    return sockets unless block_given?
    begin
      yield sockets
    ensure
      sockets.each { |s| s.close }
    end
  end

  # The addresses that can be bound, or the error of the last where none can
  def self.__sp_udp_port(addresses)
    sockets = []
    failed = nil
    addresses.each do |ai|
      sockets << ai.bind
    rescue SystemCallError => e
      failed = e
    end
    raise failed if failed && sockets.empty?
    sockets
  end

  # Every address on the one port the system picks for the first, without
  # SO_REUSEADDR, as the port is to be no other socket's. An address whose
  # family the system has no sockets for is left out.
  def self.__sp_udp_any_port(addresses)
    loop do
      sockets = []
      begin
        port = 0
        addresses.each do |ai|
          begin
            s = Socket.new(ai.pfamily, ai.socktype, ai.protocol)
          rescue SystemCallError
            next
          end
          sockets << s
          s.setsockopt(:IPV6, :V6ONLY, 1) if ai.ipv6?
          s.bind(Addrinfo.udp(ai.ip_address, port))
          port = sockets[0].local_address.ip_port
        end
        return sockets
      rescue Errno::EADDRINUSE
        sockets.each { |s| s.close }
      rescue SystemCallError
        sockets.each { |s| s.close }
        raise
      end
    end
  end

  # One datagram of each socket that has one
  def self.udp_server_recv(sockets)
    sockets.each do |s|
      msg, from, _, *controls = s.recvmsg_nonblock(exception: false)
      next if msg == :wait_readable
      at = s.local_address
      info = at.ipv6? ? controls.find { |c| c.cmsg_is?(:IPV6, :PKTINFO) } : nil
      if info
        at = Addrinfo.udp(info.ipv6_pktinfo_addr.ip_address, at.ip_port)
        yield msg, UDPSource.new(from, at) { |reply| s.sendmsg(reply, 0, from, info) }
      else
        yield msg, UDPSource.new(from, at) { |reply| s.send(reply, 0, from) }
      end
    end
  end

  def self.udp_server_loop_on(sockets, &block)
    loop do
      readable, = IO.select(sockets)
      udp_server_recv(readable, &block)
    end
  end

  def self.udp_server_loop(host = nil, port, &block)
    udp_server_sockets(host, port) { |sockets| udp_server_loop_on(sockets, &block) }
  end

  class UDPSource
    def initialize(remote_address, local_address, &reply_proc)
      @remote_address = remote_address
      @local_address = local_address
      @reply_proc = reply_proc
    end

    attr_reader :remote_address, :local_address

    def inspect = "#<#{self.class}: #{@remote_address.inspect_sockaddr} to #{@local_address.inspect_sockaddr}>"

    def reply(msg) = @reply_proc.call(msg)
  end
end
