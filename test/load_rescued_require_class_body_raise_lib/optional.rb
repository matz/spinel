require_relative "part"
class Optional
  include Comparable
  def opt = Part.new.part
end
OPT = Optional.new.opt
