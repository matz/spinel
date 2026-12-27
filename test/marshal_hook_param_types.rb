# The argument Marshal.load hands `_load` and `marshal_load` is typed by the load as well as by the program's calls
class US
  attr_reader :val
  def initialize(n) = @val = n
  def _dump(l) = "u#{@val}"
  def self._load(s) = new(s)
end
p Marshal.load(Marshal.dump(US.new(7))).val

class Both
  attr_reader :val
  def initialize(n) = @val = n
  def _dump(l) = "b#{@val}"
  def self._load(s) = new(s)
end
p Both._load(3).val + 1
p Marshal.load(Marshal.dump(Both.new(7))).val
p Marshal.load("\x04\bIu:\tBoth\ax9\x06:\x06ET").val

class Sub < US; end
p Marshal.load(Marshal.dump(Sub.new(8))).val.length

module Loads
  def marshal_dump = "m#{@v}"
  def marshal_load(x)
    @v = x
  end
end
class M
  include Loads
  attr_reader :v
  def initialize(v) = @v = v
end
o = M.new(1)
o.marshal_load(5)
p o.v + 1
p Marshal.load(Marshal.dump(M.new(3))).v
p Marshal.restore(Marshal.dump(M.new(4))).v
