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
