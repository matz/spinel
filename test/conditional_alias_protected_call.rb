class Reader
  def read = 1
  def second = 2
  protected :read, :second
  alias saved read unless ARGV.empty?
  alias saved second if ARGV.length > 1
  alias other read if ARGV.empty?
end

begin
  Reader.new.saved
rescue NoMethodError => e
  p e.message
end
begin
  Reader.new.other
rescue NoMethodError => e
  p e.message
end

class Parent
  def inherited = 10
  def hidden = 20
  def once = 30
  def twice = 40
end

class Child < Parent
  def first = 1
  def second = 2
  protected :first, :second
  alias inherited first unless ARGV.empty?
  alias inherited second if ARGV.length > 1
  alias once first if ARGV.empty?
  alias once second if ARGV.length > 1
  private :first, :second
  alias hidden first unless ARGV.empty?
  alias hidden second if ARGV.length > 1
  alias twice first if ARGV.empty?
  alias twice second if ARGV.empty?
end

p (Child.new.inherited rescue :protected)
p (Child.new.hidden rescue :private)
p (Child.new.once rescue :protected)
p (Child.new.twice rescue :private)
p Child.new.send(:once), Child.new.send(:twice)
