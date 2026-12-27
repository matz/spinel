# A constant whose value only the run tells stands ahead of the Range. (CRuby raises TypeError for the Integer.)
CC = 3 if ARGV.empty?
class A; include CC, (1..2); end
