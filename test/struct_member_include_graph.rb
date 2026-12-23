# An alias far down a chain of includes, and modules that each include all the earlier ones.
module Deep0
  def a = :mod
  alias z a
end
module Deep1; include Deep0; end
module Deep2; include Deep1; end
module Deep3; include Deep2; end
module Deep4; include Deep3; end
module Deep5; include Deep4; end
module Deep6; include Deep5; end
module Deep7; include Deep6; end
module Deep8; include Deep7; end
module Deep9; include Deep8; end
module Deep10; include Deep9; end
module Deep11; include Deep10; end
module Deep12; include Deep11; end
module Deep13; include Deep12; end
module Deep14; include Deep13; end
module Deep15; include Deep14; end
module Deep16; include Deep15; end
module Deep17; include Deep16; end
module Deep18; include Deep17; end
module Deep19; include Deep18; end
module Deep20; include Deep19; end
module Deep21; include Deep20; end
module Deep22; include Deep21; end
module Deep23; include Deep22; end
module Deep24; include Deep23; end
module Deep25; include Deep24; end
module Deep26; include Deep25; end
module Deep27; include Deep26; end
module Deep28; include Deep27; end
module Deep29; include Deep28; end
module Deep30; include Deep29; end
module Deep31; include Deep30; end
module Deep32; include Deep31; end
module Deep33; include Deep32; end
Deep = Struct.new(:a) do
  include Deep33
end
p Deep.new(7).z

module Wide0
  def a = :mod
end
module Wide1
  include Wide0
end
module Wide2
  include Wide0
  include Wide1
end
module Wide3
  include Wide0
  include Wide1
  include Wide2
end
module Wide4
  include Wide0
  include Wide1
  include Wide2
  include Wide3
end
module Wide5
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
end
module Wide6
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
end
module Wide7
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
end
module Wide8
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
end
module Wide9
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
end
module Wide10
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
end
module Wide11
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
end
module Wide12
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
end
module Wide13
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
end
module Wide14
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
end
module Wide15
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
end
module Wide16
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
end
module Wide17
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
end
module Wide18
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
end
module Wide19
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
end
module Wide20
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
end
module Wide21
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
end
module Wide22
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
end
module Wide23
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
end
module Wide24
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
end
module Wide25
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
end
module Wide26
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
end
module Wide27
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
end
module Wide28
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
end
module Wide29
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
  include Wide28
end
module Wide30
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
  include Wide28
  include Wide29
end
module Wide31
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
  include Wide28
  include Wide29
  include Wide30
end
module Wide32
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
  include Wide28
  include Wide29
  include Wide30
  include Wide31
end
module Wide33
  include Wide0
  include Wide1
  include Wide2
  include Wide3
  include Wide4
  include Wide5
  include Wide6
  include Wide7
  include Wide8
  include Wide9
  include Wide10
  include Wide11
  include Wide12
  include Wide13
  include Wide14
  include Wide15
  include Wide16
  include Wide17
  include Wide18
  include Wide19
  include Wide20
  include Wide21
  include Wide22
  include Wide23
  include Wide24
  include Wide25
  include Wide26
  include Wide27
  include Wide28
  include Wide29
  include Wide30
  include Wide31
  include Wide32
end
Wide = Struct.new(:a) do
  include Wide33
end
p Wide.new(7).a
