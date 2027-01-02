# Loaded before the package. The interpreter finds a method of an included
# module ahead of a builtin one, so Random's builtin rand and random_number are
# named again first.

class Random
  alias rand rand
  alias random_number random_number
  public :rand
  class << self
    alias rand rand
    alias random_number random_number
  end
end
