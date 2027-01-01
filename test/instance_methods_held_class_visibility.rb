# spinel: defer-refusals
# A class held in a value whose methods a block changes the visibility of, through a local that holds the class: the
# list is CRuby's, or the call raises NotImplementedError, and never a list with the method made private
$k = nil
def told?(want)
  ($k ? $k.instance_methods(false).sort : []) == want
rescue NotImplementedError
  true
end
p told?([])

class Evaled
  def one = 1
  def two = 2
end
$k = Evaled
evaled = Evaled
evaled.class_eval { private :two }
p told?([:one])

class Execed
  def one = 1
  def three = 3
end
$k = Execed
execed = Execed
execed.class_exec { private "three" }
p told?([:one])

class InstanceEvaled
  def one = 1
  def four = 4
end
$k = InstanceEvaled
instance = InstanceEvaled
instance.instance_eval { private(*[:four]) }
p told?([:one])

# the words of another class's body change no method of this one
class Other
  def five = 1
  private :five
end
class Plain
  def five = 5
end
$k = Plain
p $k.instance_methods(false)

# words that change no method of the held class: those of another class, one that changes nothing, one that runs last
def own = $k.instance_methods(false).sort
module Hiding
  def hide(*names) = private(*names)
end
class Hidden
  extend Hiding
  def five = 1
  def six = 2
  def seven = 3
  hide :five
  %w[six].each { |n| private n }
end
Hidden.class_eval { %i[seven].each { |n| private n } }
hidden = Hidden
hidden.class_eval { private :five }
plain = Plain
plain.class_eval { public :five }
p own

class Last
  def one = 1
  def eight = 8
end
$k = Last
def own_twice = own + own
p own_twice
last = Last
last.class_eval { private :eight }
