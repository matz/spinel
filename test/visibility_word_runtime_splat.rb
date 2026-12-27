# A visibility word with a splat of a value only the run gives
# (`private *instance_methods(false).grep(/\An/)`) changes each method the
# value names, among those the body defines ahead of it.
class A
  def n1 = 1
  def n2 = 2
  def o1 = 3
  p instance_methods(false).grep(/\An/).sort
  private *instance_methods(false).grep(/\An/)
  def q1 = 1
  def q2 = 2
  protected(*%w[q1 q2].map(&:to_sym))
  def r1 = 1
  names = ["r1"]
  names << "o1" if names.size > 5
  private *names
  def s1 = 1
  public *[]
  def go(o) = [n1, n2, o.q1, r1]
end
p A.new.go(A.new)
p A.private_instance_methods(false).sort
p A.protected_instance_methods(false).sort
p A.public_instance_methods(false).sort
