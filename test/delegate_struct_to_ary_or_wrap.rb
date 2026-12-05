# `o.respond_to?(:to_ary) ? (o.to_ary || [o]) : [o]` on a Struct in a
# program that requires "delegate": the `to_ary` call stands for a
# dispatch through method_missing, and its value goes into the Array the
# `||` answers.
require "delegate"

def wrap(o) = o.respond_to?(:to_ary) ? (o.to_ary || [o]) : [o]

class Array
  def self.wrap(object)
    if object.nil?
      []
    elsif object.respond_to?(:to_ary)
      object.to_ary || [object]
    else
      [object]
    end
  end
end

s = Struct.new(:foo).new(123)
p wrap(s) == [s]
p Array.wrap(s) == [s]
p Array.wrap(s).size
p Array.wrap(nil)
