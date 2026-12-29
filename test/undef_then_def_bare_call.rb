# A bare call on self of a method that a class below undefines and defines
# again later: until that body runs, it is the inherited one
class ListT < Array
  def bare = sort
  def dotted = self.sort
end
class ListS < ListT; end
class ListU < ListS; end

class NameT < String
  def bare = upcase
  def dotted = self.upcase
end
class NameS < NameT; end

class ErrT < StandardError
  def bare = message
  def dotted = self.message
end
class ErrS < ErrT; end

class OwnT
  def word = "first"
  def bare = word
  def dotted = self.word
end
class OwnS < OwnT; end

class SideT
  def self.word = "first"
  def self.bare = word
  def self.dotted = self.word
end
class SideS < SideT; end

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
def all
  [ListS.new([2, 1]), ListU.new([2, 1]), ListT.new([2, 1]), NameS.new("ab"), NameT.new("ab"),
   ErrS.new("ab"), ErrT.new("ab"), OwnS.new, OwnT.new, SideS, SideT].each do |o|
    try { o.bare }
    try { o.dotted }
  end
end

all
class ListS
  undef_method :sort
  def sort = [:own]
end
class NameS
  undef upcase
end
class ErrS
  undef_method :message
end
class OwnS
  undef_method :word
end
class SideS
  class << self
    undef_method :word
    def word = "own"
  end
end
puts "--"
all
class NameS
  def upcase = "own"
end
class ErrS
  def message = "own"
end
class OwnS
  def word = "own"
end
puts "--"
all
