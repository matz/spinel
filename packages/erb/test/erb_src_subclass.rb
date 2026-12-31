# ERB#src goes through make_compiler and set_eoutvar, as CRuby's ERB
# does: a subclass that overrides one gives the compiler its commands.
# RDoc::ERBIO writes each piece to an IO this way.
require "erb"
require "erb/compiler"

class IOTemplate < ERB
  def set_eoutvar(compiler, io_variable)
    compiler.put_cmd = "#{io_variable}.write"
    compiler.insert_cmd = "#{io_variable}.write"
    compiler.pre_cmd = []
    compiler.post_cmd = []
  end
end

class Seen < ERB
  def make_compiler(trim_mode)
    puts "make_compiler #{trim_mode.inspect}"
    super
  end
end

p IOTemplate.new("hello <%= 1 + 1 %>\n", eoutvar: "io").src
p Seen.new("a\n<%- 1 -%>\nb", trim_mode: "-").src
p Seen.new("a").src
p ERB.new("a <%= name %> b").src
# a frozen ERB answers the source too
p ERB.new("a<%= 1 %>").freeze.src
