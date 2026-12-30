require_relative 'cxl_sample'
# a full rescue handler stack raises out of a C method, at its entry, at a
# scheduling point, in rb_yield or in rb_funcall, and leaves the extension lock
# free for another thread
def down(n, how)
  if n == 0
    case how
    when :schedule then return CxlSample.schedule
    when :yield then return CxlSample.callback { |x| x }
    else return CxlSample.string_callback { 1 }
    end
  end
  begin
    down(n - 1, how)
  rescue ArgumentError
  end
end
Thread.new {}.join
[:schedule, :yield, :funcall].each do |how|
  full = 0
  (1000..1030).each do |n|
    down(n, how)
  rescue SystemStackError
    full += 1
  end
  raise "the handler stack never filled: #{how}" if full == 0
  p CxlSample.serialized
  Thread.new { p CxlSample.serialized }.join
end
