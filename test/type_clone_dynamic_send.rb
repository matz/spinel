# A dynamic send's arm (dyn_arm) skips cr_count_name during reachability; when
# make_type_clones binds that arm to a type clone, compute_reachable must mark
# the clone by scope so codegen declares and defines it.

class Token
  attr_reader :tag

  def initialize(tag)
    @tag = tag
  end
end

class Runner
  def format_msg(ok, msg)
    if msg.is_a?(String)
      "#{ok}:str:#{msg}"
    elsif msg.is_a?(Integer)
      "#{ok}:int:#{msg}:#{Token.new(msg).tag}"
    else
      "#{ok}:nil"
    end
  end

  def fail_case(msg = nil)
    format_msg(false, msg)
  end

  def run_one(m)
    send(m)
  end

  def run_arg(m, v)
    public_send(m, v)
  end

  def self.cm_format(v)
    if v.is_a?(Integer)
      "cm:int:#{v}"
    elsif v.is_a?(String)
      "cm:str:#{v}"
    else
      "cm:nil"
    end
  end

  def self.cm_default(v = nil)
    cm_format(v)
  end

  def self.cm_run(m)
    send(m)
  end
end

class SubRunner < Runner
  def case_a
    [format_msg(true, "ok"), format_msg(true, 7)]
  end
end

def top_classify(v)
  if v.is_a?(Integer)
    "top:int:#{v}"
  elsif v.is_a?(String)
    "top:str:#{v}"
  else
    "top:nil"
  end
end

def top_fail(v = nil)
  top_classify(v)
end

def top_other
  [top_classify("x"), top_classify(5)]
end

# 1. Subclass instance calling dynamic send on inherited forwarding method (0 args -> nil clone)
sub = SubRunner.new
puts sub.run_one(:case_a).inspect
puts sub.run_one(:fail_case)

# 2. Dynamic public_send passing a nil-free Integer argument (Integer clone)
puts sub.run_arg(:fail_case, 9)

# 3. Class-side dynamic send on a class method with a nil-default clone
puts Runner.cm_format("hi")
puts Runner.cm_format(3)
puts Runner.cm_run(:cm_default)

# 4. Top-level dynamic send reaching a top-level type clone
[:top_other, :top_fail].each do |nm|
  puts send(nm).inspect
end
