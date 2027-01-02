# a class's own attr gets the flag, made by a def or a class_eval's text
class OwnDef
  def self.attr(*a) = p(a)
  attr :x, true
  class_eval 'attr :y, false'
end
class OwnText
  class_eval "def self.attr(*a) = puts('text')"
  attr :x, true
  class_eval 'attr :y, true'
end
