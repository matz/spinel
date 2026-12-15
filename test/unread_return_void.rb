# A method whose value nothing reads is a void C function, whatever its
# last statement answers: a modifier if, an unless, an if with no else, a
# case's branches (when or in), an early return, a `return a, b` (its
# operands run in order, inside a begin/rescue too), a File.open block, a
# call of another such method, the call
# an initialize ends in. Each of these ended in a trailing nil or 0 so that
# its return did not box.
class Md
  def initialize
    @keys = []
    @vals = []
  end

  attr_reader :keys, :vals

  def put_pair(key, value)
    @keys << key
    @vals << value
  end
end

class Rows
  def initialize(n)
    @rows = []
    fill_rows(n)
  end

  attr_reader :rows

  def fill_rows(n)
    @rows << n if n > 0
  end
end

module Meta
  def self.modif(md, rate)
    md.put_pair("rate", rate.to_s) if rate < 1.0
  end

  def self.unless_end(md, json)
    md.put_pair("counts", json) unless json.empty?
  end

  def self.if_end(md, rate)
    if rate < 1.0
      md.put_pair("if", rate.to_s)
    end
  end

  def self.early(md, rate)
    return if rate >= 1.0
    md.put_pair("early", rate.to_s)
  end

  def self.early_value(md, rate)
    return md.put_pair("big", rate.to_s) if rate > 2.0
    md.put_pair("small", rate.to_s) if rate < 0.5
  end

  def self.by_kind(md, kind)
    case kind
    when "a" then md.put_pair("kind", "a")
    else md.put_pair("kind", kind) if kind.size > 1
    end
  end

  def self.by_pattern(md, v)
    case v
    in Integer then md.put_pair("int", v.to_s)
    in String then md.put_pair("str", v)
    end
  end

  def self.pair_out(md, flag)
    return md.keys.push("pair").size, md.vals.push("1").size if flag
    md.put_pair("solo", "3")
  end

  def self.pair_guarded(md, flag)
    begin
      return md.keys.push("guard").size, 2 if flag
      md.keys.push("guard0")
    rescue ArgumentError
      md.keys.push("rescued")
    end
  end

  def self.relay(md, rate)
    modif(md, rate)
  end

  def self.save_rows(path, vals)
    File.open(path, "w") do |f|
      vals.each { |v| f.puts v }
    end
  end
end

md = Md.new
seen = 0
[0.25, 1.5, 3.0].each do |r|
  Meta.modif(md, r)
  Meta.if_end(md, r)
  Meta.early(md, r)
  Meta.early_value(md, r)
  Meta.relay(md, r)
  seen += 1   # (a block's last value is its answer: the C holds it)
end
Meta.by_kind(md, "a")
Meta.by_kind(md, "bc")
Meta.by_kind(md, "d")
Meta.by_pattern(md, 4)
Meta.by_pattern(md, "s")
Meta.pair_out(md, true)
Meta.pair_out(md, false)
Meta.pair_guarded(md, true)
Meta.unless_end(md, "{}")
Meta.unless_end(md, "")
path = File.join(ENV["TMPDIR"] || "/tmp", "unread_return_void_#{Process.pid}.txt")
Meta.save_rows(path, md.vals)
puts File.read(path)
File.delete(path)
p md.keys, seen
p Rows.new(3).rows, Rows.new(0).rows
