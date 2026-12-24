module M
  private
  attr_accessor :hid
end
class C
  include M if ARGV.empty?
end
class D
  include M
end
p((C.new.hid rescue $!.class))
p((D.new.hid rescue $!.class))
