require_relative "regmatch"
p RegMatch.match(/(ab)/, "éab")
p $1
p RegMatch.match(/z/, "abc")
p $~
p RegMatch.match(/x/, nil)
p RegMatch.match(/x/, :box)
begin
  p RegMatch.match(/x/, 1)
rescue TypeError => e
  puts e.message
end
class Subject
  def to_str = "ok"
end
p RegMatch.match(/k/, Subject.new)
p $&
class PrivateSubject
  private def to_str = "ok"
end
p RegMatch.match(/k/, PrivateSubject.new)
p $&
class AskedSubject
  def respond_to?(name) = name == :to_str
  def to_str = "ok"
end
p RegMatch.match(/k/, AskedSubject.new)
class WrongSubject
  private def to_str = 3
end
[WrongSubject.new, Object.new].each do |subject|
  RegMatch.match(/k/, subject)
rescue TypeError => e
  puts e.message
end
p RegMatch.match(/k/, nil)
p $~
# a method that calls a C method that matches keeps its own $~, whatever the C method's name
def inner = RegMatch.search(/(inner)/, "inner")
def inner_reads
  RegMatch.search(/(in)/, "inner")
  $1
end
/(outer)/ =~ "outer"
inner
p $1
p inner_reads, $1
# ...and by whatever route: an alias, super, an operator, interpolation, a Method
class Seeker
  def initialize = nil
end
def keeps
  /(outer)/ =~ "outer"
  yield
  p $1
end
class Seeker
  def search = RegMatch.search(/(in)/, "inner")
  alias find search
  def <=>(other) = RegMatch.search(/(in)/, "inner") && 0
  def to_s = (RegMatch.search(/(in)/, "inner"); "s")
  include Comparable
end
class Deeper < Seeker
  def search = super
end
def by_alias = Seeker.new.find
def by_super = Deeper.new.search
def by_operator = Seeker.new < Seeker.new
def by_interpolation = "#{Seeker.new}"
def by_method = Seeker.new.method(:search).call
keeps { by_alias }
keeps { by_super }
keeps { by_operator }
keeps { by_interpolation }
keeps { by_method }
# ...also from a thread's block, beside a method of the C method's name
def search = nil
def in_thread = Thread.new { RegMatch.search(/o(.)/, "ot"); $1 }.value
p in_thread, search
# ...and a block or a proc sets the registers of the method it is written in
def yields = yield
def given(&block) = block.call
def in_block = (yields { RegMatch.search(/(bl)/, "bl") }; $1)
def in_passed_block = (given { RegMatch.search(/(pa)/, "pa") }; $1)
def in_lambda = (-> { RegMatch.search(/(la)/, "la") }.call; $1)
def in_argument = (yields(&-> { RegMatch.search(/(ar)/, "ar") }); $1)
def in_each = ([1].each { RegMatch.search(/(ea)/, "ea") }; $1)
p in_block, in_passed_block, in_lambda, in_argument, in_each
yields { RegMatch.search(/(top)/, "top") }
p $1
