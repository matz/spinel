# A class_eval or module_eval of a String only the run knows, on self in a
# class method only a guess may reach (a computed send to a receiver nothing is
# known of, a Method of a computed name): the program builds, and the call
# raises NotImplementedError where it runs. Each String here raises it in
# CRuby too.
def held
  yield
rescue NotImplementedError
  puts "held"
end

def src = (print "src "; "raise NotImplementedError")

class Proto
  def Proto.param(name, val)
    module_eval(<<-End, __FILE__, __LINE__ + 1)
      def #{name}
        #{val}
      end
    End
  end

  def self.bare(text) = class_eval(text)
  def self.on_self(text)
    puts "in #{name}"
    self.module_eval(text, "file")
  end
  def self.plain(text, more = nil) = "plain #{text}"
  def kept = "kept"
end

class Sub < Proto; end

module Tool
  class << self
    def build(text) = module_eval(text)
    def label(text) = "label #{text}"
  end
end

def pick(*list) = list[ARGV.size]

p pick(Proto, 1).send(pick("plain", "bare"), "y")
p pick(Sub, 1).send(pick("plain", "param"), "x", 2)
p pick(Tool, "s").public_send(pick(:label, :build), "z")
p Proto.new.kept

held { pick(Proto, 1).send(pick(:bare, :plain), src) }
held { pick(Sub, 1).send(pick(:on_self, :plain), src) }
held { pick(Tool, "s").send(pick(:build, :label), src) }
held { pick(Proto, 1).send(pick(:param, :plain), "k; end; raise NotImplementedError; def z", "1") }
m = Proto.method(pick(:param, :name))
held { m.call("k; end; raise NotImplementedError; def z", "1") }
