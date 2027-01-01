class Source
  def original = :first
  alias pick original
  alias saved pick if ARGV.empty?
  def original = :later
  def pick = :changed
end
x = Source.new
p x.original, x.pick
p Source.method_defined?(:saved)
p x.respond_to?(:saved)
begin
  p x.saved
rescue NoMethodError => error
  p error.name
end

class Skipped
  def first = :no
  alias second first
  alias third second unless ARGV.empty?
end
p Skipped.method_defined?(:third)
begin
  p Skipped.new.third
rescue NoMethodError => error
  p error.name
end

class Direct
  def read = 42
  alias current read
  alias snapshot current if ARGV.empty?
end
begin
  p Direct.new.snapshot
rescue NoMethodError => error
  p error.name
end

class Visibility
  def original = 42
  alias pick original
  alias initialize_copy pick if ARGV.empty?
end

p Visibility.public_method_defined?(:initialize_copy)

class Missing
  def original = 42
  alias pick original
  alias unavailable pick unless ARGV.empty?
end

begin
  Missing.new.unavailable
rescue NoMethodError => e
  p e.name, e.args
end

class PrivateHop
  def original = 42
  alias initialize_copy original
  alias via_copy initialize_copy if ARGV.empty?
end

p PrivateHop.public_method_defined?(:via_copy)
p PrivateHop.private_method_defined?(:via_copy)
