# frozen_string_literal: true
# A `new` on a class C found by its name: read off the class, computed, or
# spelled only in C.
require_relative 'class_lookup'

class Named
  def initialize(v) = @v = v
  attr_reader :v
end
class Computed
  def initialize(v) = @v = v
  attr_reader :v
end
class Spelled
  def initialize(v) = @v = v
  attr_reader :v
end
class Other; end

def make(k, v) = k.new(v)

p Object.const_get("Oth" + "er").name
c = Named
p make(ClassLookup.by_path(c.name), "named").v
p make(ClassLookup.by_path("Comp" + "uted"), "computed").v
p make(ClassLookup.spelled, "spelled").v
