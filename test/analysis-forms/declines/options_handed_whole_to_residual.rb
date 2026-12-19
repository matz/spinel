# The macro form leaves the call as written: a statement left as written is
# handed the options Hash itself (`proxy.add(name, opts)`), which it may
# change, and the guard after it reads an entry of it.
class Proxy
  def add(name, opts) = opts[:skip] = true
end
module M
  def proxy = Proxy.new
  def param(name, **opts)
    proxy.add(name, opts)
    attr_accessor(name) unless opts[:skip]
  end
end
class Job
  extend M
  param(:a, list: [:x])
end
p Job.instance_methods(false).sort
