# `self` inside a `class << M::D` (or `class << K`) body inside a method
# denotes the target class's singleton class, not the enclosing method's
# receiver or main.

module QualSclassMod
  class D; end
end

class UnqualSclassK; end
AliasQualD = QualSclassMod::D

class SclassHost
  def self.cls_info
    $sc_out = nil
    class << QualSclassMod::D
      $sc_out = [
        self == QualSclassMod::D.singleton_class,
        self.singleton_class?,
        self.class,
        self.name,
        self.to_s,
        to_s,
        inspect,
        name,
        itself == QualSclassMod::D.singleton_class,
      ]
    end
    $sc_out
  end

  def inst_info
    $sc_out = nil
    class << QualSclassMod::D
      1.times do
        $sc_out = [
          self == QualSclassMod::D.singleton_class,
          self.singleton_class?,
          self.class,
          self.name,
          self.to_s,
          to_s,
          inspect,
          name,
          itself == QualSclassMod::D.singleton_class,
        ]
      end
    end
    $sc_out
  end

  def inst_variants
    $sc_r1 = $sc_r2 = $sc_r3 = nil
    class << ::QualSclassMod::D; $sc_r1 = self.to_s; end
    class << AliasQualD; $sc_r2 = self.to_s; end
    class << UnqualSclassK; $sc_r3 = self.to_s; end
    [$sc_r1, $sc_r2, $sc_r3]
  end

  def inst_nested_def
    $sc_s1 = nil
    class << QualSclassMod::D
      $sc_s1 = self.to_s
      def nested_self
        self
      end
    end
    [$sc_s1, QualSclassMod::D.nested_self]
  end

  class << self
    $sc_self_in_c = [self == SclassHost.singleton_class, self.to_s]
  end

  class << QualSclassMod::D
    $sc_md_in_c = [self == QualSclassMod::D.singleton_class, self.to_s]
  end
end

def top_sclass_info
  $sc_out = nil
  class << QualSclassMod::D
    $sc_out = [
      self == QualSclassMod::D.singleton_class,
      self.singleton_class?,
      self.class,
      self.name,
      self.to_s,
      to_s,
    ]
  end
  $sc_out
end

p SclassHost.cls_info
p SclassHost.new.inst_info
p SclassHost.new.inst_variants
p SclassHost.new.inst_nested_def
p $sc_self_in_c
p $sc_md_in_c
p top_sclass_info
