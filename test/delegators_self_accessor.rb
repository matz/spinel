# `def_instance_delegators self, :m` in a module defines an instance method
# that calls the module's own: Forwardable writes the module's name where a
# Symbol accessor's text goes. An includer's `m` reaches the module's.
require "forwardable"
module Line
  extend SingleForwardable
  extend Forwardable
  def self.readline(prompt = "> ") = "#{prompt}typed"
  def self.eof? = false
  def_instance_delegators self, :readline
  def_instance_delegators self, :eof?
  private :readline
end
class Shell
  include Line
  def run = readline("$ ")
  def done? = eof?
end
s = Shell.new
p s.run, s.done?, Line.readline
p s.respond_to?(:eof?), s.respond_to?(:readline)
begin
  s.readline
rescue NoMethodError => e
  puts e.message[/private method 'readline' called/]
end
