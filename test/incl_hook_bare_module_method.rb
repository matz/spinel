module M
  def self.included(b)
    puts "#{self} #{self.name}"
    puts name
    p ancestors.size == M.ancestors.size, instance_methods(false)
  end
  def mm = 1
end
class A; include M; def aa = 2; end
