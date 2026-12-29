# Used at configure time for add_test() and at CTest discovery time for GoogleTest.
function(memoptima_set_test_labels name)
    set(primary unit integration cli fuzz installation format)
    set(functional evidence sampling forecast evaluation trends assessment linux cgroup
                   terminal compatibility regression)
    set(count 0)
    foreach(label IN LISTS ARGN)
        list(FIND primary "${label}" primary_index)
        list(FIND functional "${label}" functional_index)
        if(NOT primary_index EQUAL -1)
            math(EXPR count "${count} + 1")
        elseif(functional_index EQUAL -1)
            message(FATAL_ERROR "Unknown label '${label}' for ${name}")
        endif()
    endforeach()
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "Expected exactly one primary label for ${name}, got '${ARGN}'")
    endif()
    set_tests_properties("${name}" PROPERTIES LABELS "${ARGN}")
endfunction()

# Check every explicit registration in the calling directory, including future additions.
function(memoptima_label_directory_tests)
    set(labels_MemOptimaFormat format)
    set(labels_MemOptimaInstall installation)
    set(labels_MemOptimaFuzzCorpus.StrictJson fuzz regression)
    set(labels_MemOptimaFuzzCorpus.EvidenceRecord fuzz evidence regression)
    set(labels_MemOptimaFuzzCorpus.TerminalText fuzz terminal regression)

    set(labels_MemOptimaCli.Help cli)
    set(labels_MemOptimaCli.Version cli)
    set(labels_MemOptimaCli.UsageErrors cli)
    set(labels_MemOptimaCli.Status cli linux)
    set(labels_MemOptimaCli.Processes cli linux)
    set(labels_MemOptimaCli.Containers cli linux cgroup)
    set(labels_MemOptimaCli.Assess cli linux cgroup assessment)
    set(labels_MemOptimaCli.Monitor cli linux)
    set(labels_MemOptimaCli.Sample cli linux cgroup sampling evidence)
    set(labels_MemOptimaCli.Forecast cli forecast evidence)
    set(labels_MemOptimaCli.ForecastEvaluation cli forecast evaluation evidence)
    set(labels_MemOptimaCli.Trends cli trends evidence)
    set(labels_MemOptimaCli.TerminalEscaping cli terminal regression)
    set(labels_MemOptimaCli.EvidenceTextBounds cli terminal evidence regression)
    set(labels_MemOptimaCli.ForecastEvaluationVersions cli forecast evaluation evidence compatibility)
    set(labels_MemOptimaCli.InspectVersions cli evidence compatibility)

    get_property(names DIRECTORY PROPERTY TESTS)
    foreach(name IN LISTS names)
        memoptima_set_test_labels("${name}" ${labels_${name}})
    endforeach()
endfunction()

function(memoptima_label_core_tests)
    set(labels_ApplicationInfo unit)
    set(labels_ApplicationRunner unit)
    set(labels_ApplicationRunnerTest integration evidence terminal)
    set(labels_MonitorRunner unit linux)
    set(labels_UtcTimestamp unit)
    set(labels_UtcTimestampParser unit)

    set(labels_CgroupMemoryAssessment unit linux cgroup assessment)
    set(labels_MemoryPressure unit assessment)
    set(labels_MemoryStatus unit assessment)
    set(labels_ContainerObservationSummary unit linux cgroup)
    set(labels_ContainerIdentity unit linux cgroup)
    set(labels_DockerContainerIdTest unit linux cgroup)
    foreach(suite IN ITEMS MountInfoParser CgroupMemoryParser CgroupMemorySnapshot
            CgroupMemoryV2CollectionContract SchemaV2CgroupMemoryCollector
            SchemaV2CgroupMemoryParser PsiParser)
        set(labels_${suite} unit linux cgroup)
    endforeach()
    foreach(suite IN ITEMS CgroupMemoryReaderTest CgroupMemoryV2CollectionTest
            SchemaV2CgroupMemoryCollectorFilesystemTest DockerContainerScannerTest)
        set(labels_${suite} integration linux cgroup)
    endforeach()
    foreach(suite IN ITEMS ProcessRanker ProcessStatusParser MemorySnapshot MemInfoParser ProcessMemoryInfo)
        set(labels_${suite} unit linux)
    endforeach()

    foreach(suite IN ITEMS ReplayMetadataAccumulator ReplayMetadata SchemaV2Vocabulary
            EvidenceSchemaV2 EvidenceArtifactPath EvidenceRecordParser StrictJsonParser)
        set(labels_${suite} unit evidence)
    endforeach()
    foreach(suite IN ITEMS TrendEvidenceSessionCatalogTest EvidenceArtifactStreamTest
            EvidenceInputReaderTest EvidenceInspector)
        set(labels_${suite} integration evidence)
    endforeach()
    set(labels_TrendManifest unit evidence)
    set(labels_EvidenceForecast integration forecast evidence)
    set(labels_V2ForecastTest integration forecast evidence compatibility)
    set(labels_MemoryCurrentForecast unit forecast)
    set(labels_MemoryLimitForecast unit forecast)
    set(labels_ForecastEvaluationMetricsTest unit forecast evaluation)
    set(labels_ForecastEvaluationAnalyzerTest unit forecast evaluation)
    set(labels_ForecastEvaluationServiceTest integration forecast evaluation evidence)
    set(labels_TrendAnalysisServiceTest integration trends evidence)
    set(labels_TrendAnalyzerTest unit trends)
    set(labels_TrendSignalTest unit trends)
    set(labels_TrendSignalReplay integration trends evidence)
    set(labels_TrendSignalCompatibility unit trends compatibility)

    foreach(suite IN ITEMS DockerContainerEvidence SamplingEvidenceSample SamplingJsonlSerializer
            SchemaV2MemoryModel SchemaV2SampleModel SchemaV2Serializer)
        set(labels_${suite} unit sampling evidence)
    endforeach()
    set(labels_SamplingCount unit sampling)
    set(labels_SamplingInterval unit sampling)
    set(labels_JsonlWriterTest integration sampling evidence)
    set(labels_SamplingSessionRunnerTest integration sampling evidence)

    foreach(suite IN ITEMS Formatting UnicodeTerminalPolicy ProcessesFormatter StatusFormatter
            ContainersFormatter ContainerObservationsFormatter)
        set(labels_${suite} unit terminal)
    endforeach()
    set(labels_EvidenceInspectionFormatter unit terminal evidence)
    set(labels_ForecastEvaluationFormatter unit terminal forecast evaluation)
    set(labels_EvidenceForecastJson unit forecast evidence)
    set(labels_EvidenceInspectionJson unit evidence)
    set(labels_ForecastFormatter unit terminal forecast)
    set(labels_JsonWriter unit)
    set(labels_JsonWriterIntegration integration)
    set(labels_TrendsFormatter unit terminal trends)

    # Cross-version projection, identity, continuity and eligibility checks.
    set(compatibility_cases
        EvidenceArtifactStreamTest.OptedInReaderKeepsVersionOneProjection
        EvidenceArtifactStreamTest.SchemaV2RequiresOptInBeforeAnyCallback
        EvidenceArtifactStreamTest.RejectsMixedSchemaVersions
        EvidenceForecast.OptionalV2SourceFailuresPreserveVersionOneForecast
        ForecastEvaluationServiceTest.EquivalentSessionsPreserveRowsAndAggregates
        ForecastEvaluationServiceTest.CrossVersionOverlapRequiresSamePath
        TrendAnalysisServiceTest.PreservesEpochAcrossVersionsInEitherOrder
        TrendAnalysisServiceTest.CrossVersionOverlapUsesFullIdentityAndPathTieBreaker
        TrendAnalysisServiceTest.V2MissingCurrentAndMaximumHaveDifferentEffects
        TrendAnalysisServiceTest.V2PreservesContinuityAndLimitRules)

    # ADR-086: preserve discovery with empty sources on unrelated mounts.
    set(regressions
        MountInfoParser.AcceptsUnrelatedEmptySourcesAroundAUnifiedRoot
        MountInfoParser.UnrelatedEmptySourceDoesNotSupplyARoot
        MountInfoParser.DetectsSecondRootAfterUnrelatedEmptySource
        MountInfoParser.RejectsMalformedRecordsAndEmptyCgroupSourcesAfterAValidRoot)

    foreach(name IN LISTS memoptima_core_tests_TESTS)
        string(REGEX MATCH "^[^.]+" suite "${name}")
        set(labels ${labels_${suite}})
        if(name MATCHES "^TrendManifest[.]Loader")
            set(labels integration evidence)
        endif()
        list(FIND compatibility_cases "${name}" index)
        if(NOT index EQUAL -1)
            list(APPEND labels compatibility)
        endif()
        list(FIND regressions "${name}" index)
        if(NOT index EQUAL -1)
            list(APPEND labels regression)
        endif()
        memoptima_set_test_labels("${name}" ${labels})
    endforeach()
endfunction()

# The GoogleTest include runs first and supplies this list only after discovery.
if(DEFINED memoptima_core_tests_TESTS)
    memoptima_label_core_tests()
endif()
