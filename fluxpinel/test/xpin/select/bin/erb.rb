# The interpreter runs the eval of the source of an ERB with a binding,
# and the compiled part makes that source and runs the rest.
require "erb"

class Page
  def initialize
    @title = "T"
  end

  def helper(s) = "H(#{s})"

  def fib(k) = k < 2 ? k : fib(k - 1) + fib(k - 2)

  def render(tpl, rows)
    x = 5
    out = ERB.new(tpl, trim_mode: "-").result(binding)
    later = 1
    out
  end

  def show(tpl) = ERB.new(tpl).run(binding)

  def each_row(tpl, rows)
    rows.map { |r| ::ERB.new(tpl, eoutvar: "@buf").result(binding) }
  end

  def with_block(tpl, &blk)
    pr = ->(n, s = "p") { "#{s}#{n + 1}" }
    ERB.new(tpl, trim_mode: nil).result(binding)
  end

  def failing(tpl)
    ERB.new(tpl).result(binding)
  rescue NameError => e
    # the interpreter raises a NoMethodError, which is a NameError
    "NameError: #{e.message[/'[^']*'/]}"
  end
end

page = Page.new
puts page.render("<%= @title %> <%= helper(x) %> <% rows.each do |q| -%>[<%= q %>]<% end -%> <%= later.inspect %>", [1, 2])
page.show("shown <%= tpl.size %> <%= Page.name %>\n")
p page.each_row("<%= r * 2 %>", [1, 2])
puts page.with_block("<%= pr.call(1) %> <%= pr.call(2, 'q') %> <%= blk.call(2, 'a') %> <%= blk.call([1], k: 2) %>") { |n, s| "#{s.inspect}#{n}" }
puts page.failing("<%= nothing_here %>")
top = "top"
puts ERB.new("<%= top %> <%= fresh.inspect %> \u65e5\u672c <%= '\u8a9e' %>").result(binding)
fresh = 1
puts ERB.new("n=<%= n %>").result_with_hash(n: 1)
puts ERB::Util.html_escape("<")
puts page.fib(20)
