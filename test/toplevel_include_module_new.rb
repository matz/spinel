# A top-level include of a module made by Module.new gives Object its methods
Early = Module.new { def early(*a) = [:early, a] }
Late = Module.new do
  def self.included(base) = puts("into #{base}")
  def late(x = 0) = [:late, x]
end
Hidden = Module.new do
  private

  def hidden = :hidden
end
Maybe = Module.new { def maybe = :maybe }
Named = Module.new do
  def named = :named
  def inspect = "named"
end
class Plain; end
Shown = Module.new do
  private def inspect = "shown"
  def shown = :shown
end
Shut = Module.new { private def shut = :shut }
Opened = Module.new { def opened = :opened }
Opened.module_eval { def inspect = "opened" }
module Same
  def same = :same
end
module Holder
  Same = Module.new { attr_reader :hidden }
  Twin = Module.new { def inspect = "holder" }
end
module Twin
  def twin = :twin
end
module Trio
  def trio = :trio
end
Holder::Trio = Module.new { def inspect = "holder" }
SIZED = Plain.new.inspect.size > 7
include Named
Told = Module.new do
  def told = :told
  def method_missing(n, *a) = n == :ask ? [:ask, a] : super
  def respond_to_missing?(n, p = false) = n == :ask || super
end

class Child
  def late(x) = [:child, super(x + 1)]
end

V = [5, "s", nil]
begin
  5.early
rescue NoMethodError
  puts "not yet"
end
include Early
V.each { |v| p v.early(1) }
p 5.early(2), early(3), Object.include?(Early)
include Late
p Child.new.late(1), :a.late, late(4)
include Hidden
p hidden
begin
  5.hidden
rescue NoMethodError => e
  puts e.message
end
include Maybe if V.size == 3
p 5.maybe, maybe
p SIZED, named
include Opened
p opened
include Same if V.size == 3
p 5.same, same
include Twin, Trio
p 5.twin, 5.trio

# A `module` body of the name beside the Module.new, with a method Object has
Reopened = Module.new { def reopened = 1 }
module Reopened
  def to_s = "reopened"
end
module Holder
  module Beside
    def beside = 2
    def to_s = "beside"
  end
end
Beside = Module.new { def beside = 1 }
include Reopened, Beside
p 5.reopened, 5.beside

def told_of(x)
  x.told
rescue NoMethodError
  :none
end
p told_of(5)
include Told
p told
include Shown
include Shut if V.size == 3
p SIZED, shown, shut
