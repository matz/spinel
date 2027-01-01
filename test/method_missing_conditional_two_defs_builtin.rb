# Two defs of method_missing under an `if` that did not run, in a reopened
# BasicObject and in Kernel: nothing above either answers a super.
class BasicObject
  if ::ARGV.size > 0
    def method_missing(name, *args) = 1
    def method_missing(name, *args) = 2
  end
end

module Kernel
  if ARGV.size > 0
    def method_missing(name, *args) = 3
    def method_missing(name, *args) = 4
  end
end

class Plain
  def here = :here
end

p Plain.new.here
begin
  Plain.new.lent(2)
rescue NoMethodError => e
  p e.class
end
