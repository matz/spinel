# A visibility word names instance methods: one only a singleton has, `private def self.x` too, raises NameError.
module Tools
  def helper = :h
end
class Base
  def shared = :s
  def self.make = new
end
class Kid < Base
  include Tools
  def self.helper = :class_side
  def self.shared = :class_shared
  def self.late = 1
  private :helper, :shared
  def late = 2
  private :late
  if ARGV.empty?
    def cond = 3
  end
  def self.cond = 4
  private :cond
  private def self.odd = 5 rescue 0
end rescue puts($!.message)
%i[helper shared late cond].each do |m|
  Kid.new.public_send(m)
rescue NoMethodError => e
  puts e.message
end
p Kid.helper, Kid.shared, Kid.late, Kid.cond, Kid.odd
module Fns
  def self.go = 1
  begin
    module_function :go
  rescue NameError => e
    puts e.message
  end
  begin
    protected def self.on = 2
  rescue NameError => e
    puts e.message, e.name.inspect
  end
end
p Fns.go, Fns.on
class Top
  begin
    private def self.x = 1
  rescue NameError => e
    puts e.message
  end
end
p Top.x
