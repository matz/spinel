# In a kept block's iterator, a call to a method of Object whose name a class
# method has too is still the self's an instance_exec gives: it was refused.
class Example
  def expect(actual) = (p actual)
end
class App
  def self.post(path, x) = "App.post #{path} #{x}"
  def self.expect(x) = (p [:app, x])
end
class Own
  def expect(actual) = (p actual)
  def post(a, b) = "own #{a} #{b}"
end
$list = []
def it(&block) = $list << block
module Helpers
  def client = "abc"
  def post(client, path) = [client, path]
end
include Helpers
it { expect(Array.new(2) { post(client, "boards") }) }
it { expect([1].map { post(client, "boards") }) }
it { expect([3, 4].each_slice(1).map { |x| post(client, x) }) }
[Example.new, Own.new, App].each { |o| $list.each { |b| o.instance_exec(&b) } }
