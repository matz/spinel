# The reader of message in a class under a path, in one that Class.new makes,
# and as private.
class Plain
  attr_reader :message
  def initialize = @message = 5
end

module App
  class Error < StandardError
    attr_reader :message
    def initialize(m, code: 1) = @message = "app #{m} #{code}"
  end
end

class App::Late < App::Error
  attr_reader :message
  def initialize(m) = @message = "late #{m}"
end

Made = Class.new(StandardError) do
  attr_reader :message
  def initialize(m) = @message = "made #{m}"
end

Base = Class.new(ArgumentError)
class Under < Base
  attr_reader :message
  def initialize(m) = @message = "under #{m}"
end

class Hidden < StandardError
  def initialize(m) = @message = "hidden #{m}"
  def text = message
  private
  attr_reader :message
end

[App::Error, App::Late, Made, Under].each do |k|
  raise k, "a"
rescue => e
  p e.message
end
begin
  raise App::Error.new("b", code: 2)
rescue App::Error => e
  p e.message
end
begin
  raise Made, "c"
rescue Made => e
  p e.message
end
p Plain.new.message, Hidden.new("d").text
begin
  Hidden.new("d").message
rescue NoMethodError => e
  p e.name
end

# the writer of an accessor beside a class with a writer alone
class Worded < StandardError
  attr_writer :to_s
  def said = @to_s
end
class Both < StandardError
  attr_accessor :to_s, :note
end
begin
  raise Worded
rescue => e
  e.to_s = "w"
  p e.said
end
begin
  raise Both
rescue => e
  e.to_s = "b"
  e.note = 1
  p e.to_s, e.note
end
