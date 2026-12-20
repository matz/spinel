# Exception#full_message lists the causes of the exception after its own
# lines, nearest first, each with its message, class and frames; order
# :bottom reverses the whole under the Traceback heading. A cause with no
# backtrace takes the call's place, and a cause met before ends the chain.
norm = ->(s) { s.gsub(/^(\tfrom |\t\d+: from )?.*?exception_full_message_cause\.rb:/, 'F:') }
# a release build keeps a raise's own frame alone, so each exception of the
# chain is given the frames CRuby's would carry
def raise_with(msg, *frames)
  e = RuntimeError.new(msg)
  e.set_backtrace(frames)
  raise e
end
def inner; raise_with("origin", "F:6:in 'Object#inner'", "F:8:in 'Object#mid'", "F:13:in 'Object#outer'", "F:18:in '<main>'"); end
def mid
  inner
rescue
  raise_with("intermediate", "F:10:in 'Object#mid'", "F:13:in 'Object#outer'", "F:18:in '<main>'")
end
def outer
  mid
rescue
  raise_with("last", "F:15:in 'Object#outer'", "F:18:in '<main>'")
end
begin
  outer
rescue => e
  ex = e
end
puts norm[ex.full_message(highlight: false, order: :top)]
puts "---- bottom"
puts norm[ex.full_message(highlight: false, order: :bottom)]
puts "---- highlight"
puts norm[ex.full_message(highlight: true, order: :top)].inspect
puts "---- no backtrace on the cause"
begin
  raise RuntimeError.new("Some runtime error"), cause: RuntimeError.new("Some other runtime error")
rescue => e2
end
puts norm[e2.full_message(highlight: false)]
puts "---- no cause"
begin
  raise "alone"
rescue => e3
end
puts norm[e3.full_message(highlight: false)]
puts norm[e3.full_message(highlight: false, order: :bottom)]
puts "---- never raised"
puts norm[RuntimeError.new("fresh").full_message(highlight: false)].sub(/F:\d+/, "F:N")

# each cause's message is asked for nearest-first in both orders, as CRuby
# asks before it recurses: a counting #message numbers them the same
class Counting < StandardError
  @@n = 0
  def message; @@n += 1; "count #{@@n}"; end
end
begin
  begin
    begin
      raise Counting
    rescue
      raise Counting
    end
  rescue
    raise Counting
  end
rescue => e
  puts norm.(e.full_message(highlight: false, order: :bottom))
end

# a chain of any length is listed whole; only a repeat ends it
def deep(i)
  if i.zero?
    raise "c0"
  else
    begin
      deep(i - 1)
    rescue
      raise "c#{i}"
    end
  end
end
begin
  deep(70)
rescue => e
  p e.full_message(highlight: false).lines.grep(/\(RuntimeError\)/).size
  p e.full_message(highlight: false, order: :bottom).lines.grep(/\(RuntimeError\)/).size
end

# a cause's #message that changes the exception: the outer part shows its
# backtrace as it was in both orders, as CRuby reads it before the causes
$outer = nil
class Tamper < StandardError
  def message
    $outer.set_backtrace(["changed.rb:9:in 'x'"])
    "tamper"
  end
end
[:top, :bottom].each do |order|
  begin
    begin
      t = Tamper.new
      t.set_backtrace(["F:94:in 'block in <main>'", "F:91:in 'Array#each'", "F:91:in '<main>'"])
      raise t
    rescue
      raise_with("outer", "F:96:in 'block in <main>'", "F:91:in 'Array#each'", "F:91:in '<main>'")
    end
  rescue => e
    $outer = e
    puts norm.(e.full_message(highlight: false, order: order))
  end
end

# a cause's #message that relinks the chain: the walk goes on from the
# cause it was at, and the exceptions it has shown stay shown
class Relink < StandardError
  def message
    begin
      raise $outer, cause: StandardError.new("replacement")
    rescue
    end
    "relink"
  end
end
begin
  begin
    begin
      raise "deepest"
    rescue
      raise Relink
    end
  rescue
    raise "outer"
  end
rescue => e
  $outer = e
  parts = e.full_message(highlight: false).lines.grep(/\((RuntimeError|Relink|StandardError)\)/)
  p parts.size, parts.map { |l| l[/\((\w+)\)/, 1] }, e.cause.message
end

# a plain cause in a program whose other classes override #message keeps
# its own text
begin
  begin
    raise "plain cause text"
  rescue
    raise Tamper
  end
rescue => e
  $outer = e
  puts norm.(e.full_message(highlight: false, order: :bottom)).lines.grep(/plain cause/).size
end
