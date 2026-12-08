# An autoload registered in a program that also reads a class_eval text in a
# class body: the text's methods are known by name, so the autoload is
# registered as it is without it. The texts: a heredoc over a list, a text
# of attr, alias_method and def self forms, and a text of one literal def.
$LOAD_PATH.unshift File.join(__dir__, "autoload_class_eval_text_names")
require_relative "autoload_class_eval_text_names/ace"

class Logger2
  %w[info warn].each do |level|
    class_eval <<~RUBY
      def #{level}(msg) = "#{level}: " + msg
    RUBY
  end
end

class Box
  [:size].each do |m|
    class_eval <<~RUBY
      attr_accessor :#{m}
      alias_method :width, :#{m}
      def self.build = new
    RUBY
  end
end

class Plain
  class_eval "def hello = :hello"
end

p Ace.store
p Logger2.new.info("x"), Logger2.new.warn("y")
b = Box.build
b.size = 3
p b.width
p Plain.new.hello
p Ace::Store.instance_method(:kind).owner
