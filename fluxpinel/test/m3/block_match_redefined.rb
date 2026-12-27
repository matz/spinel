# A method that the program gives a simple name can match, in a block too
RE = /b(\d)/
def y = ("zz9" =~ /z(\d)/; yield; p $~[0])
def plain = ("a7" =~ /a(\d)/; y { 1 + 1 }; p $~[0])
plain
class Quiet; attr_reader :size; def initialize = @size = 1; def ==(o) = o.size == 1; def succ = 2; end
def quiet = ("a7" =~ /a(\d)/; y { Quiet.new.size + 1 }; p $~[0])
quiet
class Regexp; alias_method :succ, :match; end
def aliased = ("a7" =~ /a(\d)/; y { RE.succ("ab2c") }; p $~[0])
aliased
class Sized; def size = ("ab2c"[RE]; yield if false; 2); end
def sized = y { Sized.new.size }
sized
class Made; def initialize = ("ab2c"[RE]; yield if false); end
def made = y { Made.new }
made
plain
