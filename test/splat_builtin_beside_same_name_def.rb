# A splat into a builtin's fixed-count method, beside methods of the same
# name in the program: a delegator's forward of the name (which hands its
# list on to the same name) and a method taking the builtin's own counts
# leave the splat dispatched on its length.
require 'forwardable'

class Entry
  extend Forwardable
  def_delegators :@stat, :directory?, :symlink?
  def initialize(path) = @stat = File.lstat(path)
end

class Node
  def directory? = false
end

def dir?(x, *a) = x.directory?(*a)

e = Entry.new(".")
p e.directory?, e.symlink?
p dir?(File.lstat(".")), dir?(Node.new)
begin
  e.directory?(1)
rescue ArgumentError => ex
  p ex.message
end
begin
  dir?(Node.new, 1)
rescue ArgumentError => ex
  p ex.message
end
