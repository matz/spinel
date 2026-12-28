# A class method called by its bare name after a read of the class's own
# instance variable, in the same list, in a block that instance_eval or
# class_eval runs on one of several classes.
class K
  @v = 1
  @w = :one
  def self.cm = @v
end

class L
  @v = 2
  @w = :two
  def self.cm = @v
end

[K, L].each { |k| k.instance_eval { p @v, cm } }
[K, L].each { |k| k.class_eval { p @v, @w, cm } }
[K, L].each { |k| p k.instance_eval { [cm, @v, @w, cm] } }
[K, L].each do |k|
  k.instance_eval { p [@v, cm, @w], cm }
  k.instance_eval { p @w, [@w, [@v, cm]], cm }
end
