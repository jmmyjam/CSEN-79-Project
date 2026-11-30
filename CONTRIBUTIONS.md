# **Sarah Gupte** — Quality Lead

I was responsible for testing and verifying the functionality, correctness, and reliability of the application. I developed unit tests for the linked list, binary search tree, topic tree, command parser, and alert service to verify individual components and identify potential issues with edge cases. I also made regression test scripts with the expected output files to verify that the application followed the specified output requirements. These scripts covered hierarchical topic matching, price thresholds, scheduled deliveries, inbox capacity, and user history. I also compared the output of the data structure implementations against their STL alternatives to verify functional consistency across the implementation choices. I performed AddressSanitizer and UndefinedBehaviorSanitizer testing to identify potential memory management issues and undefined behavior. I generated and maintained testing logs to document unit test results, sanitizer results, output discrepancies, and implementation comparisons. These logs provided evidence of the testing performed. Through these testing activities, I identified and communicated application issues to my teammates. I developed and tested the demonstration script. I also did the project documentation such as the README.md, CMakeLists.txt, and Design Decision Records. 

# **Jimmy Lee** -

# **Stepan Leontev** - Benchmark Lead

Implemented most of `SUB` scheduling logic: one-time `at HH:MM` and recurring `every H` deliveries, integrating them with the service’s time progression and delivery queue. Added `below <threshold>` price-watch subscriptions to alert users when an item’s price falls below their threshold, using both the custom and alternate tree implementations. Also added duplicate-subscription protection and improved unsubscribe handling, queued-event cancellation, alert ordering, and command-output consistency. 

For the benchmarking part, expanded the C++ harness and developed a Python suite to generate and replay workloads and collect operation-count, timing, and memory measurements. The suite compares the baseline data structures with STL-backed alternatives, records results in CSV files, and generates plots across several workloads. Added benchmark scaffolding and updated the README with instructions for building and running the experiments.

Finally, helped maintain the project integritiy, cleareing out extraneous files and fixed errors in the documentation.

# **Sathvik Kumar** - 