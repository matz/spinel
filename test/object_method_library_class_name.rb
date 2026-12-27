# A method of Object of a name only a library class of CRuby's has (`error`,
# Gem::SourceFetchProblem's), whose answer widens after the call is first
# read: every receiver got a NoMethodError.
class Example
  def expect(actual) = (p actual)
end
$list = []
def it(&block) = $list << block
module Helpers
  def error(code, field = nil) = [code, field]
  def wordy(code, field = 2) = {"code" => code, "field" => field}
end
include Helpers
it { expect(error("a")) }
it { expect(wordy("x")) }
$list.each { |b| Example.new.instance_exec(&b) }
