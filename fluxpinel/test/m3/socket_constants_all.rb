# Socket has the names and values that the system defines, as CRuby's has:
# the runtime's table gives them (lib/sp_io.c). IO's own are left out.
require "socket"
names = (Socket.constants - IO.constants).sort.select { |n| Socket.const_get(n).is_a?(Integer) }
names.each { |n| puts "#{n} #{Socket.const_get(n)}" }
puts names.size > 100
p Socket::AF_INET == Socket::PF_INET
begin
  Socket::SO_NO_SUCH_NAME
rescue NameError => e
  puts e.message
end
