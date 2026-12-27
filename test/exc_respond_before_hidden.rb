# respond_to? on a rescued exception, asked before a later body makes the
# method private or undefines it, is true
class StandardError
  def tag = 1
  def note = 1
  def tone = 1
  def mood = 1
end
class KeyError
  def detail = 1
end
class Below < KeyError
end
class Own < StandardError
  def tag = 2
  def note = 2
end
class Bare < StandardError
end

def tag?(k)
  raise k, "x"
rescue StandardError => e
  e.respond_to?(:tag)
end

def note?(k)
  raise k, "x"
rescue StandardError => e
  e.respond_to?(:note)
end

def detail?(k)
  raise k, "x"
rescue StandardError => e
  e.respond_to?(:detail)
end

p tag?(KeyError), tag?(Below), tag?(Own), tag?(Bare)
p note?(Own), note?(Bare)
p detail?(KeyError), detail?(Below), detail?(Own)

class KeyError
  private def tag = 3
  private def detail = 2
end
class Own
  private def tag = 3
  undef note
end
class Bare
  undef_method :tag
  private def note = 3
end
p tag?(StandardError), note?(StandardError), detail?(Own)

# hidden from the class's own first body on, wherever it stands
class Late < StandardError
  private def tone = 4
  undef_method :mood
end
class Later < Late
end
def tone?(k)
  raise k, "x"
rescue StandardError => e
  [e.respond_to?(:tone), e.respond_to?(:tone, true)]
end
def mood?(k)
  raise k, "x"
rescue StandardError => e
  [e.respond_to?(:mood), e.respond_to?(:mood, true)]
end
p tone?(Late), mood?(Late), tone?(Later), mood?(Later), tone?(KeyError)

# a private method no other body gives the name of was never public
class KeyError
  private def only_private = 1
end
def only?(k)
  raise k, "x"
rescue StandardError => e
  e.respond_to?(:only_private)
end
p only?(KeyError), only?(Below), only?(IOError)
