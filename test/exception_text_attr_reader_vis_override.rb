# User-defined private / attr_writer in an exception class keep the attribute
# call as written, while unaffected visibility wrappers in Class.new still work.
$log = []

class EOwnPriv < StandardError
  def self.private(*names)
    $log << [:priv, names]
  end
  private attr_reader :message
end

class EOwnWr < StandardError
  def self.attr_writer(*names)
    $log << [:writer, names]
  end
  attr :message, true
end

EAnon = Class.new(StandardError) do
  private
  public attr_reader :message
  def initialize(m) = @message = m
end

p $log
begin
  raise EAnon, "anon"
rescue => e
  p [:eanon, e.message]
end
