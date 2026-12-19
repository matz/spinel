require "socket"

names = %i[SOL_SOCKET SO_KEEPALIVE IPPROTO_TCP NOPE]
p names.map { |c| Socket.const_defined?(c) }
p names.map(&:to_s).map { |c| Socket.const_defined?(c) }
p %i[SOL_SOCKET SO_KEEPALIVE].all? { |c| Socket.const_defined? c }
%w[bad Not-a-name bad::Foo :: A:: Not-a-name::X].each do |name|
  begin
    Socket.const_defined?(name)
  rescue NameError => e
    p e.message
  end
end
p %w[SpinelMissing::Value ::TCP_NODELAY].map { |name| Socket.const_defined?(name) }

# Initial uppercase and titlecase letters are valid even without an ASCII spelling.
%w[Éa ǅa ℤa éa 猫 Aé].each do |name|
  begin
    p Socket.const_defined?(name)
  rescue NameError => error
    p error.message
  end
end

# A path can reach Socket through Object only once. An empty segment
# reports the original path, and a miss leaves the suffix unexamined.
p Socket.const_defined?("Socket::Socket::SOL_SOCKET")
p Socket.const_defined?("Socket::SOL_SOCKET", false)
p Socket.const_defined?("::Socket::SOL_SOCKET", false)
p Socket.const_defined?("Socket::Constants::SOL_SOCKET")
%w[Socket::::SOL_SOCKET Socket::Missing::bad Socket::SOL_SOCKET::X].each do |name|
  begin
    p Socket.const_defined?(name)
  rescue NameError, TypeError => error
    p error.class, error.message
  end
end
begin
  p Socket.const_defined?(:"Socket::SOL_SOCKET")
rescue NameError => error
  p error.message
end

# Validate only segments reached by lookup, preserving binary names.
p Socket.const_defined?("Missing::A\xFF")
p Socket.const_defined?("A\xFF".b)
begin
  p Socket.const_defined?("Socket::A\xFF")
rescue EncodingError => error
  p error.message
end
