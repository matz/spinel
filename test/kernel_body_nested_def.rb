# A def inside a begin, a rescue or an ensure of a reopened Kernel's body is defined where that part runs
module Kernel
  begin
    def early = 3
    raise "x"
    def never = 1
  rescue
    def seen = 2
    private def hid = 4
    def own = 5
    private :own
  ensure
    def last = 6
  end
end
p respond_to?(:never, true), respond_to?(:seen, true), respond_to?(:early), respond_to?(:hid), respond_to?(:hid, true)
begin
  never
rescue NameError => e
  p e.class
end
begin
  5.never
rescue NoMethodError => e
  p e.message
end
p early, seen, hid, own, last, 5.send(:seen), "q".last, Kernel.seen
[:hid, :own].each do |m|
  5.public_send(m)
rescue NoMethodError => e
  p e.message
end

# a word of the body ahead of the statement, and defs of both kinds calling each other
module Kernel
  private
  def one = 1
  begin
    Integer("zz")
  rescue ArgumentError
    def two = one + 1
    def three = two + one
  end
  public
  begin
    def four = three + 1
  ensure
    def five = 5
  end
end
class Z
  def go = three
end
p two, three, Z.new.go, 5.four, "s".five
begin
  5.two
rescue NoMethodError => e
  p e.message
end

module Kernel
  module_function
  begin
    raise "x"
  rescue
    def modfn = 7
  end
end
p Kernel.modfn, modfn

# with blocks
module Kernel
  begin
    Integer("12")
    def through(&b) = inner(&b)
    def inner = yield(self)
    def twice(x) = [yield(x), yield(x)]
  rescue ArgumentError
  end
end
p 5.through { |x| x + 1 }
through { |x| p x.to_s }
p twice(3) { |v| v + 1 }
