# An attr ahead of the mixin may raise first. (CRuby raises NameError.)
Class.new { attr_reader :""; include 3 }
