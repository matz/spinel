# Array.new's block runs at once, on the self an instance_exec gives the kept
# block around it: it left that block unmarked, and its own calls were refused.
class Example
  attr_reader :tag
  def initialize(tag) = @tag = tag
  def expect(actual) = (p [tag, actual])
end
$list = []
def it(&block) = $list << block
module Helpers
  def client = "abc"
  def post(client, path) = [client, path]
end
include Helpers
def tag = "main"
it { expect(Array.new(2) { |i| [i, post(client, "boards")] }) }
it { expect(Array.new(2) { @tag }) }
it { expect(Array.new(2) { self.tag }) }
it { expect(Array.new(1) { Array.new(2) { |i| [i, tag, client] } }) }
it { expect(Array.new(2) { |i| [1].map { |x| x + i + client.size } }) }
it { expect(Array.new(2) { |i| next 0 if i == 0; client }) }
$list.each_with_index { |b, i| Example.new(i).instance_exec(&b) }
