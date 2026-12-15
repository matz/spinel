class MfCtor
  def initialize
    case "i_inside"
    when /i_(.*)/ then nil
    end
    yield
  end
end

def mf_arg(x)
  yield
  /inner_(.*)/ =~ "inner_body" if x == 99
end

def mf_pred
  /w_(.*)/ =~ "w_inner"
  yield
end

class MfParent
  def run
    /p_(.*)/ =~ "p_parent"
    yield
  end
end

class MfChild < MfParent
  def run
    /c_(.*)/ =~ "c_child"
    super { 0 }
    p $1
  end
end

/(m.*)/ =~ "main"
MfCtor.new { 0 }
p $1

/old_(.*)/ =~ "old_before"
mf_arg(/arg_(.*)/ =~ "arg_after") { 0 }
p $1

/(m.*)/ =~ "main"
mf_pred { /b_(.*)/.match?("b_blk") }
p $1

MfChild.new.run

# the frame follows the arguments and precedes the parameter defaults
def dflt_a(x, y = (/d_(.*)/ =~ "d_default"))
  /m_(.*)/ =~ "m_body"
  yield
end
/old_(.*)/ =~ "old_before"
dflt_a(/arg_(.*)/ =~ "arg_after") { 0 }
p $1
def dflt_b(x, y = "d_default"[/d_(.*)/, 1])
  yield
end
dflt_b("a_arg".sub(/a_/, "")) { 0 }
p $~[0]

class KcArg
  def initialize(x, y = (/kd_(.*)/ =~ "kd_dflt")); /ki_(.*)/ =~ "ki_body"; yield; end
end
/main_(.*)/ =~ "main_x"
KcArg.new(/ka_(.*)/ =~ "ka_arg") { 0 }
p $1

class SupArgP
  def run(x, y = (/pd_(.*)/ =~ "pd_dflt")); /pp_(.*)/ =~ "pp_parent"; yield; end
end
class SupArgC < SupArgP
  def run
    /c_(.*)/ =~ "c_child"
    super(/sa_(.*)/ =~ "sa_arg") { 0 }
    p $1
  end
end
SupArgC.new.run
