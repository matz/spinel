# ERB renders any Ruby in a tag under Fluxpinel, which has eval: result,
# result(binding), result_with_hash, the trim mode "-", src, def_method
# and the escapes.

require "erb"

def mask(s) = s.to_s.gsub(/\S*\/(\w+\.rb)/, '\1').gsub(/0x\h+/, "0xX")

puts ERB.new("a <%= 1 + 1 %>").result
puts ERB.new("<%= x %> and <%= y.upcase %>").result_with_hash(x: 3, y: "s")
puts ERB.new("<%# comment %>[<%% literal %>]").result

y = 4
items = %w[a b]
puts ERB.new("<% items.each do |i| %>i=<%= i %> y=<%= y %>\n<% end %>").result(binding)
puts ERB.new("<% 2.times do |i| %>n<%= i %><% end %>").result(binding)

class View
  def initialize = @name = "view"
  def render(t) = ERB.new(t).result(binding)
  def hello = "hello"
end
puts View.new.render("<%= @name %> <%= hello %>")

p ERB.new("<%- if true -%>\n  yes\n<%- end -%>\nend\n", trim_mode: "-").result
p ERB.new("a\n  <%- 1 -%>\nb\n", trim_mode: "-").result

e = ERB.new("a<%= 1 %>b")
puts e.src
p e.src.frozen?

class Host; end
ERB.new("v=<%= v %> a=<%= a %>").def_method(Host, "render(v, a)", "tpl.erb")
puts Host.new.render(1, 2)
m = ERB.new("<%= 40 + 2 %>").def_module
p Object.new.extend(m).erb
c = ERB.new("<%= self.class %>").def_class
p c.new.result.match?(/\A#<Class:0x\h+>\z/)
class Page
  extend ERB::DefMethod
  def_erb_method("show(n)", ERB.new("n=<%= n %>"))
end
puts Page.new.show(5)

# A subclass gives the compiler its own commands, as RDoc::ERBIO does.
class IOTemplate < ERB
  def set_eoutvar(compiler, io_variable)
    compiler.put_cmd = "#{io_variable}.write"
    compiler.insert_cmd = "#{io_variable}.write"
    compiler.pre_cmd = []
    compiler.post_cmd = []
  end
end
io = +""
def io.write(s) = concat(s)
IOTemplate.new("hello <%= 1 + 1 %>\n", eoutvar: "io").result(binding)
p io
require "erb/util"
require "erb/version"
require "erb/def_method"
p ERB.new("<%# coding: US-ASCII %>hello").encoding, ERB.new("hello").encoding
class Noted < ERB
  def src = "# #{encoding}\n" + super
end
puts Noted.new("a").src
frozen = ERB.new("a<%= 1 %>").freeze
p frozen.result, frozen.result_with_hash({}), frozen.src.frozen?

t = ERB.new("l1\n<%= raise 'boom' %>\n")
t.filename = "tpl.erb"
t.lineno = 10
begin
  t.result
rescue => ex
  puts mask(ex.message), mask(ex.backtrace.first)
end
p t.filename, t.lineno
begin
  ERB.new("<%= nope %>").result_with_hash(a: 1)
rescue NameError => ex
  puts ex.class
end
p ERB.new("x").result_with_hash({})
$stdout.sync = true
ERB.new("run<%= 1 %>\n").run

p ERB::Util.html_escape("<a href=\"x\">&'</a>")
p ERB::Util.h(nil), ERB::Util.h(12), ERB::Util.h(:"<s>")
p ERB::Escape.html_escape("a<b")
p ERB::Util.url_encode("a b&c/d~e_f-g.é")
p ERB::Util.u("x y")
include ERB::Util
p h("<>"), u("<>")
p ERB::VERSION.class, ERB.version == ERB::VERSION
