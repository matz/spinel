# A top-level include, or one in `class Object`, that runs after a call of
# a name its module adds: the call finds no method before the include, and
# the module's after it, as for an include in a program class.
module Inner
  def greet = kept
end
include Inner
p((greet rescue "none"))
module Tail
  def kept = 1
end
include Tail
p greet

module Late
  def late_word = :late
end
p((late_word rescue "none"))
class Object
  include Late
end
p late_word
p 3.late_word
