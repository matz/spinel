# The locals that the template of an ERB gets, where the class has a
# method with the name of a local, and the differences from CRuby that
# the build tells (docs/design.md, section 3.3.22).
require "erb"

$mark = "G"

class Frame
  def title = "METHOD"

  def q = "METHODQ"

  def eval(*) = "MYEVAL"

  def print(*) = puts("MYPRINT")

  # a call in a default value is no parameter: title is nil at the ERB
  def default(tpl, a = title)
    out = ERB.new(tpl).result(binding)
    title = "later"
    out + a + title
  end

  # the q of the block is another local
  def beside(tpl)
    [1].each { |i| q = i }
    out = ERB.new(tpl).result(binding)
    q = 2
    out + q.to_s
  end

  # a block has n as its own at each run: nil
  def own(tpl, rows)
    rows.map { |r| h = ERB.new(tpl).result(binding); n = h.size; "#{h}#{n}" }
  end

  def shown(tpl) = ERB.new(tpl).run(binding)

  # a splat in a parameter that takes an Array apart
  def apart(tpl, (x, *y), rows)
    rows.map { |(id, *tags)| ERB.new(tpl).result(binding) }.join(" ")
  end

  # the code in a heredoc of the template runs ahead of the binding
  # A write after the call on its line runs after the binding, and
  # title is nil there.
  def heredoc
    out = ERB.new(<<~TEXT).result(binding); title = 2
      #{z = 1}<%= z.inspect %><%= title.inspect %>
    TEXT
    out + title.to_s
  end

  # a heredoc that starts ahead of the call on its line writes q first
  def heredocs
    first = <<~FIRST; out = ERB.new(<<~TEXT).result(binding)
      #{q = 1}
    FIRST
      <%= q.inspect %>
    TEXT
    out + first
  end

  # in the body of one heredoc, the write after the call runs later
  def inner
    <<~OUTER
      #{ERB.new('<%= title.inspect %>').result(binding)}#{title = 2}
    OUTER
  end

  # Ruby reads the body of the heredoc ahead of the write on its line
  def outer
    out = <<~OUTER; q = 1
      #{ERB.new('<%= q.inspect %>').result(binding)}
    OUTER
    out + q.to_s
  end

  # CRuby gives true, "G", :frame and 9 here
  def frame(tpl)
    x = 5
    out = ERB.new(tpl).result(binding)
    "#{out} #{x}"
  end

  # the template has the block of the method: one with a name
  def given(tpl, &inner) = ERB.new(tpl).result(binding)

  # a parameter of a block hides the name, and the def writes it
  def hidden(tpl, &item) = [1, 2].map { |item| ERB.new(tpl).result(binding) }

  def written(tpl, &b)
    b ||= proc { "default" }
    ERB.new(tpl).result(binding)
  end

  # one with no name, also from a block of the method
  def bare(tpl) = [1].map { |i| ERB.new(tpl).result(binding) }.first

  # a return of the block leaves this method
  def left(tpl)
    out = bare(tpl) { |x| return "returned #{x}" }
    "not returned #{out}"
  end
end

f = Frame.new
puts f.default("<%= title.inspect %> ")
puts f.beside("<%= q.inspect %> ")
p f.own("<%= n.inspect %><%= r %>", [1, 2])
f.shown("<%= 1 + 1 %> shown\n")
puts f.apart("<%= [x, y, id, tags].inspect %>", [1, 2, 3], [[7, "a", "b"], [8, "c"]])
puts f.heredoc
puts f.heredocs
puts f.inner
puts f.outer
puts f.given("<%= yield 1 %> <%= inner.call(2) %> <%= block_given? %>") { |x| "g#{x}" }
puts f.given("<%= block_given? %>")
p f.hidden("<%= item %><%= yield item %>") { |n| n * 2 }
puts f.written("<%= block_given? %> <%= b.call %>")
puts f.bare("<%= yield i, k: 2 %>") { |x, k: 0| "b#{x}#{k}" }
puts f.bare("<%= [1, 2].map { |n| yield n }.inspect %>") { |n| next n * 2 }
puts f.bare("a<%= yield %>b") { break "broke" }
puts f.left("a<%= yield 7 %>b")
begin
  f.bare("<%= yield %>")
rescue LocalJumpError => e
  puts e.message
end
want = ARGV.empty? ? "true G :frame 9" : "true  nil 5"
got = f.frame("<% x = 9 %><%= block_given? %> <%= $mark %> <%= __method__.inspect %>") { 1 }
puts got == want ? "frame: as the build tells" : "frame: #{got}"
