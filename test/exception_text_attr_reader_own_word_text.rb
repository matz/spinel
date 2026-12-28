# The program's own attr_reader or attr comes from a String: a text given to
# class_eval, or the names of an alias_method.
class Text < StandardError
  class_eval "def self.attr(*n) = puts('text')"
  attr :message
  def initialize(m) = @message = "own #{m}"
end

class Heredoc < StandardError
  class_eval <<~RUBY
    def self.attr(*n)
      puts "heredoc"
    end
  RUBY
  attr :message
end

class Names < StandardError
  class << self
    alias_method "attr_reader", "attr_writer"
  end
  attr_reader :message
end

# (a longer name in a text is another word)
class Plain < StandardError
  NOTE = "def self.attr_accessors(*n)"
  attr_accessor :message
  def initialize(m) = @message = "plain #{m}"
end

[Text, Heredoc, Names, Plain].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
