# The macro form leaves the call as written: the options a statement left as
# written was handed (`**opts`) hold an Array, which that code may change, and
# the guard after it reads that Array (`opts[:list].empty?`).
class Proxy
  def add(name, **opts) = opts[:list].clear
end
module M
  def proxy = Proxy.new
  def param(name, **opts)
    proxy.add(name, **opts)
    attr_accessor(name) unless opts[:list].empty?
  end
end
class Job
  extend M
  param(:a, list: [:x])
end
p Job.instance_methods(false).sort
