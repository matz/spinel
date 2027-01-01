require_relative "syserr"
def describe_error(e)
  p e.class, e.errno, e.message
end
["a/file", nil, ""].each do |msg|
  describe_error(SysErrors.make(msg))
  describe_error(SysErrors.make_str(msg))
  begin
    SysErrors.fail_path(msg)
  rescue SystemCallError => e
    describe_error(e)
  end
  begin
    SysErrors.fail_str(msg)
  rescue SystemCallError => e
    describe_error(e)
  end
end
