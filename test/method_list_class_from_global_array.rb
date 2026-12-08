# The instance method lists of a class read out of a global's or a class
# variable's Array.

class ATest
  def test_a = :a
end

class BTest
  def test_b = :b
  def test_c = :c
end

$classes = []
$classes << ATest
p $classes.first.public_instance_methods(false)
p $classes.first.instance_methods(false)
$classes.push(BTest)
$classes.each { |k| p k.public_instance_methods(false).sort }

$mixed = [ATest]
$mixed << "text"
p $mixed.first.public_instance_methods(false)

class Runner
  @@classes = []

  def self.add(k)
    @@classes << k
    nil
  end

  def self.run
    @@classes.each { |k| p k.instance_methods(false).sort }
    nil
  end
end

Runner.add(BTest)
Runner.add(ATest)
Runner.run
