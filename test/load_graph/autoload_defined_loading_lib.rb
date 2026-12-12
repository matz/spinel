$loading_seen = [defined?(LoadingConst)]
LoadingConst = 7 unless defined?(LoadingConst)
$loading_seen << defined?(LoadingConst) << defined?(LoadingClass)
class LoadingClass
  def self.v = 3
end
$loading_seen << defined?(LoadingClass)
