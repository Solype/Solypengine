# Example plugin depending on another: prints the stats plugin's counts
# when the engine stops.
solypengine_add_plugin(stats_report DEPENDS stats)
