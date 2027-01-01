# KeyError and NameError carry prepended CRuby modules (DidYouMean::Correctable,
# ErrorHighlight::CoreExt) ahead of themselves in builtin_method_tables.inc.
# Verify:
# 1. builtin_answers_first_ahead_of sees their methods ahead of Object reopenings.
# 2. builtin_super_owner(..., after_root=1) on a reopened prepended exception
#    method (NameError#receiver) does not treat the class itself as its own
#    super owner.
# 3. Socket class methods (including non-BAC and inherited ones like
#    Socket.do_not_reverse_lookup and IPSocket.getaddress) resolve ahead of
#    Object reopenings via BMT without a hardcoded table.
require "socket"

class Object
  def key
    :obj_key
  end

  def name
    :obj_name
  end

  def do_not_reverse_lookup
    :obj_dnrl
  end

  def getaddress(x = nil)
    :obj_getaddress
  end
end

class NameError
  def receiver
    super
  end
end

def read_key(x)
  x.key
end

def read_name(x)
  x.name
end

p read_key(KeyError.new("m", key: :k))
p read_key("s")
p read_name(NameError.new("m", :n))
p read_name("s")
p Socket.do_not_reverse_lookup == true || Socket.do_not_reverse_lookup == false
p IPSocket.getaddress("127.0.0.1")
p "x".do_not_reverse_lookup
p "x".getaddress("127.0.0.1")
begin
  NameError.new("m", :n).receiver
  puts "unexpected"
rescue NoMethodError
  puts "super_missing_ok"
end
