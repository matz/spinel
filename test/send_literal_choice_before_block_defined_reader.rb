# A send whose name is one of two literals calls one of those two only: a
# method a later call defines, through a block that call runs, is not there
# before that call, whatever the send runs ahead of it.
class Base; def late = :base; end
class Solo
  define_singleton_method(:install) { attr_reader :ready; nil }
end
p((Base.new.public_send((ARGV.empty? ? :late : :itself)) rescue $!.class))
p((Solo.new.ready rescue $!.class))
Solo.install
p Solo.new.ready
