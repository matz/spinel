# A constant of a builtin class comes before one of the same name in a module that Object includes.
module Flags
  LOCK_EX = 7
  MAX = 8
  Stat = 9
  PLAIN = 10
end

class Object
  include Flags
end

class File
  def self.lock = LOCK_EX
  def self.stat = Stat
  def self.plain = PLAIN
  def lock = [1].map { LOCK_EX }
end

class Float
  def top = MAX
end

p File.lock, File.stat, File.plain
File.open(__FILE__) { |f| p f.lock } if File.exist?(__FILE__)
p 1.0.top == Float::MAX, Float::MAX > 9
p File::LOCK_EX, File::Stat, File::PLAIN
p LOCK_EX, MAX, Stat
