# A class's own method lists (the `false` forms) hold a name its visibility
# word makes of an inherited method or a module's, once the word runs. A word
# that keeps the visibility adds nothing. Each shape has its own classes.

class PlainBase
  private def a = 1
  def b = 2
end
class PlainKid < PlainBase
  def own = 1
  public :a
  private :b
end
p PlainKid.public_instance_methods(false).sort
p PlainKid.private_instance_methods(false).sort
p PlainKid.instance_methods(false).sort
p PlainKid.new.public_methods(false).include?(:a)

module PlainMod
  private def a = 1
  def b = 2
end
class PlainIncluder
  include PlainMod
  def own = 1
  p public_instance_methods(false).sort
  public :a
  public :b
  p public_instance_methods(false).sort
end

class OpenBase
  private def a = 1
end
class OpenKid < OpenBase
  def own = 1
end
p OpenKid.public_instance_methods(false).sort
class OpenKid
  public :a if ARGV.size == 0
end
p OpenKid.public_instance_methods(false).sort
p OpenKid.new.public_methods(false).include?(:a)
p OpenBase.public_instance_methods(false)
class OpenGrand < OpenKid
end
p OpenGrand.public_instance_methods(false)

class SkipBase
  private def a = 1
end
class SkipKid < SkipBase
  def own = 1
  public :a if ARGV.size == 1
end
p SkipKid.public_instance_methods(false)

class ShutBase
  def a = 1
end
class ShutKid < ShutBase
  def own = 1
  private :a if ARGV.size == 0
end
p ShutKid.public_instance_methods(false)
p ShutKid.private_instance_methods(false)
