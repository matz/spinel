def Float(x) = "top_f #{x}"
def Integer(x) = "top_i #{x}"
def Array(x) = "top_a #{x}"
def Hash(x) = "top_h #{x}"
def format(x) = "top_fmt #{x}"

class Foo
  def run_self
    [
      self.Float("1.5"),
      self.Integer("42"),
      self.Array(9),
      self.Hash(nil),
      self.format("hi"),
    ]
  end

  def run_bare
    [
      Float("1.5"),
      Integer("42"),
      Array(9),
      Hash(nil),
      format("hi"),
    ]
  end
end

class OwnOverride
  def Float(x) = "own_f #{x}"
  def run = self.Float("2.5")
end

class Blank < BasicObject
  def run = (self.Float("1.5") rescue :nometh)
end

f = Foo.new
p [:self, f.run_self]
p [:bare, f.run_bare]
p [:send, f.send(:Float, "1.5")]
p [:ext, (f.Float("1.5") rescue :priv)]
p [:own, OwnOverride.new.run]
p [:blank, Blank.new.run]
