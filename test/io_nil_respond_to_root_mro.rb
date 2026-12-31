class BasicObject
  private
  def bo_priv_obj_pub; 1; end
  public
  def bo_pub_obj_priv; 2; end
  def bo_undeffed_in_obj; 3; end
  def bo_redefined_in_obj; 4; end
  def bo_late_redef; 5; end
end

module Kernel
  def kern_undeffed_in_obj; 6; end
end

class Object
  def bo_priv_obj_pub; 10; end
  private
  def bo_pub_obj_priv; 20; end
  public
  undef_method :bo_undeffed_in_obj
  undef_method :kern_undeffed_in_obj
  undef_method :bo_redefined_in_obj
  def bo_redefined_in_obj; 40; end
  undef_method :bo_late_redef
  def obj_pub_file_def; 50; end
  def obj_pub_io_undef; 51; end
  def obj_pub_late_io_undef; 52; end
  private
  def directory?; 60; end
  def size; 61; end
  def flush; 62; end
  def to_i; 63; end
  public
  def nil_undeffed; 64; end
  def top_redef; 65; end
  undef_method :top_redef
  undef_method :to_s
end

def top_redef; 66; end
public :top_redef

class File
  def obj_pub_file_def; 70; end
end

class IO
  undef_method :obj_pub_io_undef
end

class NilClass
  undef_method :nil_undeffed
end

class Regexp
  def rx_only; 80; end
end

def pick_str(f); f ? nil : "hi"; end
def pick_io(f); f ? nil : $stdout; end
def check_top(x); x.respond_to?(:top_redef); end

p $stdout.respond_to?(:bo_priv_obj_pub)
p $stdout.respond_to?(:bo_priv_obj_pub, true)
p $stdout.respond_to?(:bo_pub_obj_priv)
p $stdout.respond_to?(:bo_pub_obj_priv, true)
p $stdout.respond_to?(:bo_undeffed_in_obj)
p $stdout.respond_to?(:kern_undeffed_in_obj)
p $stdout.respond_to?(:obj_pub_file_def)
p File.stat(".").respond_to?(:obj_pub_io_undef)
p $stdout.respond_to?(:obj_pub_io_undef)
p $stdout.respond_to?(:obj_pub_late_io_undef)
p File.stat(".").respond_to?(:directory?)
p $stdout.respond_to?(:flush)
p $stdout.respond_to?(:size, true)
p File.stat(".").respond_to?(:flush, true)
flag = true
p $stdout.respond_to?(:size, flag)
flag = false
p $stdout.respond_to?(:size, flag)
p $stdout.respond_to?(:rx_only)
p pick_io(true).respond_to?(:to_i)
p pick_io(false).respond_to?(:to_i)
p pick_io(true).respond_to?(:nil_undeffed)
p pick_io(false).respond_to?(:nil_undeffed)
p [pick_io(true).respond_to?(:nil_undeffed), pick_io(false).respond_to?(:nil_undeffed)]
p check_top(nil)
p pick_str(true).respond_to?(:bo_undeffed_in_obj)
p pick_str(false).respond_to?(:bo_undeffed_in_obj)
p pick_str(true).respond_to?(:bo_redefined_in_obj)
p pick_str(true).respond_to?(:kern_undeffed_in_obj)
p pick_str(true).respond_to?(:to_s)
p pick_str(true).respond_to?(:bo_late_redef)
p $stdout.respond_to?(:bo_late_redef)

class IO
  undef_method :obj_pub_late_io_undef
end

class Object
  def bo_late_redef; 99; end
end

p $stdout.respond_to?(:obj_pub_late_io_undef)
p pick_str(true).respond_to?(:bo_late_redef)

class NilClass
  def to_s; "nil!"; end
  remove_method :to_s
end

p pick_str(true).respond_to?(:to_s)
p pick_str(true).respond_to?(:to_s, true)
p pick_str(false).respond_to?(:to_s)
p nil.respond_to?(:to_s)
p pick_io(true).respond_to?(:to_s)
