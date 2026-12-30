# A program's own Process.spawn may drop IO.popen's private mark, so the
# check of unknown spawn keys is off: popen still takes its IO options.
module Quiet
  def spawn(*a, **o) = super(*a, **o.except(*o.keys.grep(/\A_/)))
end
Process.singleton_class.prepend(Quiet)
p IO.popen("echo b", binmode: true, &:read)
p IO.popen(["echo", "c"], external_encoding: "UTF-8", &:read)
# a wrapper that takes only the keywords it knows still works with popen
module Strict
  def spawn(*args, out:)
    super(*args, out: out)
  end
end
Process.singleton_class.prepend(Strict)
p IO.popen("printf hello", &:read)
