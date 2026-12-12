$log = []

class NilClass
  def pick_str
    yield("nil") if block_given?
    "from_nil"
  end

  def plain_str
    "plain_nil"
  end

  def only_nil_str
    yield("only") if block_given?
    "only_nil"
  end
end

class Box
  def initialize(v)
    @v = v
  end

  def pick_str
    @v ? 42 : "from_box"
  end

  def plain_str
    @v ? 7 : "plain_box"
  end
end

def run_value(flag, bflag)
  x = flag ? Box.new(bflag) : nil
  x.pick_str { |tag| $log << tag }
end

def run_stmt(flag, bflag)
  x = flag ? Box.new(bflag) : nil
  x.pick_str { |tag| $log << "stmt:#{tag}" }
  $log.length
end

def run_plain(flag, bflag)
  x = flag ? Box.new(bflag) : nil
  x.plain_str
end

def run_only_nil(flag)
  x = flag ? Box.new(true) : nil
  begin
    x.only_nil_str { |tag| $log << tag }
  rescue NoMethodError
    "raised"
  end
end

p nil.pick_str { |tag| $log << "direct:#{tag}" }
p nil.only_nil_str { |tag| $log << "direct:#{tag}" }
p run_value(true, true)
p run_value(true, false)
p run_value(false, false)
p run_stmt(true, true)
p run_stmt(false, false)
p run_plain(true, true)
p run_plain(true, false)
p run_plain(false, false)
p run_only_nil(false)
p run_only_nil(true)
p $log
