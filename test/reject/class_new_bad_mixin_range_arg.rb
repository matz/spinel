# A Range literal may raise first. (CRuby raises ArgumentError.)
Class.new { include(1.."x") }
