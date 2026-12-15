# --emit-rbs writes the attrs a class's `class << self` declares, as
# `attr_accessor self.x`, typed by the class-level ivar that is their slot;
# a subclass that inherits them writes none, and a name the class also
# defs is written once, as that def.
class Conf
  @level = 3
  @mode = "a"
  class << self
    attr_accessor :level
    attr_reader :mode
    attr_writer :tag
    attr_reader :size
    def size = 2
    def tag_s = @tag
  end
end
class Sub < Conf
end
Conf.level = 4
Conf.tag = "x"
p Conf.level, Conf.mode, Conf.size, Conf.tag_s, Sub.level
