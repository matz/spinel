# a program may give a literal another each, which runs the block under another self
class Array
  def each(&b) = String.instance_eval(&b)
end
class K
  class << self
    [].each { p new.class }
  end
end
