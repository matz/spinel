# A class's own method list read in the body ahead of a visibility word
# whose name only the run gives (`private x.first`) lists the methods as
# they are there, public until the word runs.
class A
  def n1 = 1
  def o1 = 3
  x = instance_methods(false).sort
  p x
  private x.first
  p instance_methods(false).sort
end
p A.private_instance_methods(false)
