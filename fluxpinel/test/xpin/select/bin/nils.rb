# A file that the interpreter runs (plugins/nils.rb) gives nil to
# variables of a compiled object, each held as one type: Plain never has
# nil in them, and Cleared may.
class Plain
  attr_accessor :list, :text, :table, :time, :regexp, :other, :job

  def initialize
    fill
  end

  def fill
    @list = [1, 2]
    @text = "abc"
    @table = { "a" => 1 }
    @time = Time.at(0).utc
    @regexp = /a/
    @other = Other.new
    @job = proc { 1 }
  end

  def calls
    { list: -> { @list.sum }, text: -> { @text.size }, table: -> { @table["a"] }, time: -> { @time.year },
      regexp: -> { @regexp.match?("a") }, other: -> { @other.val }, job: -> { @job.call } }
  end

  def call(name) = calls[name].call
end

class Other
  def initialize = @val = 5
  def val = @val
end

class Cleared
  attr_accessor :list, :text, :table, :other

  def initialize
    @list = [1, 2]
    @text = "abc"
    @table = { "a" => 1 }
    @other = Other.new
  end

  def clear = (@list = @text = @table = @other = nil)
  def list_sum = @list.sum
  def text_size = @text.size
  def table_a = @table["a"]
  def other_val = @other.val
end

# ...and Started has until `start`
class Started
  attr_accessor :list, :text, :table, :other

  def start
    @list = [1, 2]
    @text = "abc"
    @table = { "a" => 1 }
    @other = Other.new
    self
  end

  def list_sum = @list.sum
  def text_size = @text.size
  def table_a = @table["a"]
  def other_val = @other.val
end

Member = Struct.new(:list)
class Members
  def self.one = Member.new([1, 2])
  def self.sum(m) = m.list.sum
end

plain = Plain.new
p %i[list text table time regexp other job].map { |n| plain.call(n) }
cleared = Cleared.new
p [cleared.list_sum, cleared.text_size, cleared.table_a, cleared.other_val]
cleared.clear
started = Started.new.start
p [started.list_sum, started.text_size, started.table_a, started.other_val]
p Members.sum(Members.one)

load File.join(__dir__, "../plugins", "nils.rb")
