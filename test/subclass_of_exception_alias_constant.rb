# a class whose superclass is a constant the program assigned from a builtin
# exception (MyErr = StandardError; class CustomErr < MyErr): raise accepts it,
# and a rescue of the builtin catches it. The class was taken for a plain object
# and raise answered TypeError.
MyErr = StandardError
class CustomErr < MyErr
end
r = begin
  raise CustomErr, "ok"
rescue StandardError => e
  [e.class.name, e.message]
end
p [CustomErr.superclass.name, CustomErr < StandardError, r]
begin
  raise CustomErr
rescue CustomErr => e
  p e.message
end
Base2 = MyErr
class Deep < Base2; end
begin
  raise Deep, "deep"
rescue MyErr => e
  p [e.class.name, e.message, e.is_a?(StandardError)]
end
p Deep.ancestors.include?(StandardError)
